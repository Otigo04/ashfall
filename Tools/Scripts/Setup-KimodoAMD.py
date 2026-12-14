"""Set up Epic's Kimodo plugin (UE 5.9) on an AMD Radeon RX 7700 XT / 7800 XT.

The engine pins a CUDA build of PyTorch, which cannot use a Radeon card. This installs the
engine's other pinned packages into the project and AMD's ROCm PyTorch in place of the CUDA one,
then stops Unreal from reinstalling the pinned set on the next start.

Run it once per project, with the editor closed:
    & "F:\\UE5\\UE_5.9\\Engine\\Binaries\\ThirdParty\\Python3\\3.13\\Win64\\python.exe" `
        Tools\\Scripts\\Setup-KimodoAMD.py "<path to the .uproject>"

The packages live in <project>/Intermediate, so run it again after deleting that folder.
<project>/Config/UserEngine.ini (this machine only, keep it out of git) stops Unreal from putting
the CUDA build back. The script is safe to repeat.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROCM_INDEX = "https://stable.repo.amd.com/rocm/whl-next/"
ROCM_PACKAGES = [
    "torch[device-gfx1101]==2.15.0+rocm10.2.0",
    "torchvision[device-gfx1101]==0.29.2+rocm10.2.0",
    "torchaudio==2.11.1+rocm10.2.0",
]
REPLACED_PACKAGES = ("torch", "torchvision", "torchaudio")
# Removed before the install, so no files of another build stay behind.
UNINSTALL_FIRST = REPLACED_PACKAGES + (
    "amd-torch-device-gfx1101", "amd-torch-device-gfx110x", "amd-torchvision-device-gfx1101")
PLUGINS = ("AnimGenOffline", "Kimodo")
# Wheels the Kimodo plugin ships because UE's installer cannot handle them. Order matters.
PLUGIN_WHEELS = ("antlr4_python3_runtime-4.9.3-py3-none-any.whl", "omegaconf-2.3.0-py3-none-any.whl")

CHECK_SCRIPT = """import torch, unreal
unreal.log(f"KIMODOCHECK torch={torch.__version__} gpu={torch.cuda.is_available()}"
           + (f" device={torch.cuda.get_device_name(0)}" if torch.cuda.is_available() else ""))
"""


def step(text):
    print(f"\n== {text}", flush=True)


def read_text(path):
    data = path.read_bytes()
    encoding = "utf-16" if data[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8-sig"
    return data.decode(encoding), encoding


def set_ini_values(path, section, values):
    """Set keys in one ini section and leave every other line as it is."""
    text, encoding = read_text(path) if path.exists() else ("", "utf-8")
    newline = "\r\n" if "\r\n" in text else "\n"
    lines = text.splitlines()
    header = f"[{section}]"
    if header not in lines:
        lines += ([""] if lines else []) + [header]
    start = lines.index(header) + 1
    end = next((i for i in range(start, len(lines)) if lines[i].startswith("[")), len(lines))
    body = lines[start:end]
    for key, value in values.items():
        body = [line for line in body if not line.startswith(f"{key}=")]
        body.insert(0, f"{key}={value}")
    lines[start:end] = body
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes((newline.join(lines) + newline).encode("utf-8" if encoding == "utf-8-sig" else encoding))


def enable_plugins(uproject):
    """Add the plugins to the .uproject by text insertion, so its formatting stays."""
    text = uproject.read_bytes().decode("utf-8")
    newline = "\r\n" if "\r\n" in text else "\n"
    missing = [name for name in PLUGINS if not re.search(rf'"Name"\s*:\s*"{name}"', text)]
    if not missing:
        print("Plugins already listed.")
        return
    entries = [
        newline.join([
            "\t\t{",
            f'\t\t\t"Name": "{name}",',
            '\t\t\t"Enabled": true,',
            '\t\t\t"TargetAllowList": [ "Editor" ]',
            "\t\t}",
        ])
        for name in missing
    ]
    plugins = re.search(r'"Plugins"\s*:\s*\[', text)
    if not plugins:
        closing = text.rstrip().rfind("}")
        block = f',{newline}\t"Plugins": [{newline}' + f",{newline}".join(entries) + f"{newline}\t]{newline}"
        text = text[:closing].rstrip() + block + text[closing:]
    else:
        depth, position = 1, plugins.end()
        while depth:
            depth += {"[": 1, "]": -1}.get(text[position], 0)
            position += 1
        head = text[:position - 1].rstrip()
        separator = "" if head.endswith("[") else ","
        text = head + separator + newline + f",{newline}".join(entries) + f"{newline}\t]" + text[position:]
    uproject.write_bytes(text.encode("utf-8"))
    print("Enabled: " + ", ".join(missing))


def run_editor(engine, uproject, script, log):
    exe = engine / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
    command = (f'"{exe}" "{uproject}" -run=pythonscript -script="{script}" '
               f'-unattended -nullrhi -nosound -abslog="{log}"')
    subprocess.run(command, stdout=subprocess.DEVNULL, timeout=900)
    return log.read_text(encoding="utf-8", errors="replace")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("uproject", type=Path)
    parser.add_argument("--engine", type=Path, default=Path(r"F:\UE5\UE_5.9"))
    args = parser.parse_args()

    uproject = args.uproject.resolve()
    project = uproject.parent
    if uproject.suffix != ".uproject" or not uproject.is_file():
        sys.exit(f"Not a .uproject file: {uproject}")
    running = subprocess.run(
        ["powershell", "-NoProfile", "-Command",
         "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | ForEach-Object CommandLine"],
        capture_output=True, text=True).stdout
    if uproject.name.lower() in running.lower():
        sys.exit("Close the editor of this project first.")

    logs = project / "Saved" / "Logs"
    logs.mkdir(parents=True, exist_ok=True)
    check_script = project / "Intermediate" / "KimodoCheck.py"
    check_script.parent.mkdir(parents=True, exist_ok=True)
    check_script.write_text(CHECK_SCRIPT, encoding="utf-8")

    step("Enabling the plugins")
    enable_plugins(uproject)

    step("Turning off Unreal's automatic pip install on this machine")
    # Unreal does not keep this key in Saved/Config; the user layer in Config is read and left alone.
    set_ini_values(project / "Config" / "UserEngine.ini",
                   "/Script/PythonScriptPlugin.PythonScriptPluginSettings",
                   {"bRunPipInstallOnStartup": "False"})

    step("Starting the editor once to collect the required packages (takes a while)")
    run_editor(args.engine, uproject, check_script, logs / "KimodoSetup.log")
    pip_dir = project / "Intermediate" / "PipInstall"
    python = pip_dir / "Scripts" / "python.exe"
    requirements = pip_dir / "merged_requirements.txt"
    if not python.is_file() or not requirements.is_file():
        sys.exit(f"Unreal did not create {requirements}. See {logs / 'KimodoSetup.log'}")

    step("Installing the engine's pinned packages, hash checked, without the CUDA PyTorch")
    kept = []
    for line in requirements.read_text(encoding="utf-8").splitlines():
        match = re.match(r"\s*([A-Za-z0-9_.\-]+)==", line)
        if match:
            name = match.group(1).lower()
            if name not in REPLACED_PACKAGES and not name.startswith("nvidia"):
                kept.append(line)
    filtered = pip_dir / "requirements_amd.txt"
    filtered.write_text("\n".join(kept) + "\n", encoding="utf-8")
    pip = [str(python), "-m", "pip", "--disable-pip-version-check", "install", "-q"]
    subprocess.run(pip + ["--require-hashes", "--no-deps", "-r", str(filtered)], check=True)

    step("Installing AMD's ROCm PyTorch (several GB)")
    subprocess.run([str(python), "-m", "pip", "--disable-pip-version-check", "uninstall", "-q", "-y",
                    *UNINSTALL_FIRST], check=True)
    subprocess.run(pip + ["--index-url", ROCM_INDEX] + ROCM_PACKAGES, check=True)

    step("Installing the wheels that come with the plugin")
    wheels = (args.engine / "Engine" / "Plugins" / "Experimental" / "Animation" / "Kimodo"
              / "Content" / "Python" / "Lib" / "wheels")
    subprocess.run(pip + ["--no-deps", "--no-index"] + [str(wheels / name) for name in PLUGIN_WHEELS], check=True)

    step("Setting Kimodo to run on the GPU with the 4 bit text encoder")
    set_ini_values(project / "Saved" / "Config" / "WindowsEditor" / "EditorPerProjectUserSettings.ini",
                   "/Script/Kimodo.KimodoSettings",
                   {"ModelPlacement": "Gpu", "TextEncoderPlacement": "Gpu", "TextEncoderPrecision": "Nf4"})

    step("Checking the result inside Unreal")
    output = run_editor(args.engine, uproject, check_script, logs / "KimodoSetup.log")
    result = re.search(r"KIMODOCHECK (.*)", output)
    print(result.group(1) if result else "No result. See Saved/Logs/KimodoSetup.log")
    if not result or "gpu=True" not in result.group(1):
        sys.exit("Setup failed: Unreal's Python does not see the GPU.")
    print("\nDone. Kimodo also needs a Hugging Face token with access to Meta-Llama-3-8B-Instruct.")


if __name__ == "__main__":
    main()

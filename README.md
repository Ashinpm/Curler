curler

curler is a lightweight C++ command-line utility that sends prompts and piped terminal diagnostics to the Google Gemini API. Built specifically for fast CLI troubleshooting, it formats responses with numbered steps, ANSI color-coding for shell commands, and options to extract executable commands directly from the output.

Features

• Pipe-Friendly Diagnostics: Automatically reads up to 32 KB of piped stdin (such as logs, stack traces, or command outputs) and combines it with your prompt.
• Command Highlighting & Filtering: Highlights shell commands in green or strips everything except runnable commands (--commands-only) using Markdown code fences and common Linux command prefixes (sudo, ip, nmcli, systemctl, journalctl, etc.).
• Output Slicing: Control verbosity directly from the CLI with word limits (-W) and line slicing (--head, --tail).
• Proxy & Debug Support: Respects standard HTTPS_PROXY / ALL_PROXY environment variables via libcurl and includes a --debug-url flag for verbose request inspection.

Prerequisites

To build curler, you need a C++17 (or newer) compiler and the following libraries:
• libcurl (libcurl4-openssl-dev on Debian/Ubuntu)
• nlohmann/json (nlohmann-json3-dev on Debian/Ubuntu)

Installing Dependencies (Ubuntu / Debian)

bash
sudo apt update
sudo apt install -y g++ libcurl4-openssl-dev nlohmann-json3-dev
Use code with caution.

Build & Installation

Assuming your source file is named curler.cpp:
bash
g++ -std=c++17 -O2 -Wall -Wextra curler.cpp -lcurl -o curler
Use code with caution.
(Optional) Build with trace logging enabled:
bash
g++ -std=c++17 -O2 -DDEBUG curler.cpp -lcurl -o curler
Use code with caution.
Move the binary to a directory in your PATH:
bash
sudo mv curler /usr/local/bin/
Use code with caution.

Configuration

Provide your Gemini API key using either an environment variable or a local config file:
1. Environment Variable:bash
export GEMINI_API_KEY="your_api_key_here"
Use code with caution.
2. Configuration File:bash
mkdir -p ~/.config/curler
echo "your_api_key_here" > ~/.config/curler/gemini.key
chmod 600 ~/.config/curler/gemini.key
Use code with caution.

Usage

text
Usage: curler [-m model] [-W words] [--head N] [--tail N] [--commands-only] [--no-color] [--debug-url] <prompt>
Env: GEMINI_API_KEY = (or ~/.config/curler/gemini.key), HTTPS_PROXY / ALL_PROXY
Use code with caution.

Options


Flag	Description
-m <model>
	Specify the Gemini model to query (default: gemini-3.5-flash-lite).
-W <words>
	Truncate the response after a maximum number of words.
--head <N>
	Output only the first N lines of the response.
--tail <N>
	Output only the last N lines of the response.
--commands-only
	Print only detected shell commands and code block contents.
--no-color
	Disable ANSI green color highlighting on commands.
--debug-url
	Print the target URL, byte count, proxy settings, and verbose libcurl output.
-h, --help
	Display usage instructions and exit.


Examples

Ask a quick CLI question:
bash
curler "how to find which process is listening on port 8080"
Use code with caution.
Pipe failing service logs for troubleshooting:
bash
journalctl -u nginx -n 50 --no-pager | curler "why is nginx failing to start?"
Use code with caution.
Extract only the commands from a response:
bash
curler --commands-only "reset a stuck network interface with nmcli"
Use code with caution.
Use a specific model and limit output length:
bash
ip addr | curler -m gemini-2.5-flash -W 100 "summarize active interfaces"
Use code with caution.

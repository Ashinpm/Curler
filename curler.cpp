#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#ifdef DEBUG
    #define TRACE() std::cerr << "[TRACE] " << __func__ << " (" << __FILE__ << ":" << __LINE__ << ")\n"
    #define TRACE_MSG(msg) std::cerr << "[TRACE] " << __func__ << " (" << __FILE__ << ":" << __LINE__ << "): " << msg << "\n"
#else
    #define TRACE() ((void)0)
    #define TRACE_MSG(msg) ((void)0)
#endif

using json = nlohmann::json;

namespace {

size_t write_cb(void* contents, size_t size, size_t nmemb, void* userp) {
    auto* out = static_cast<std::string*>(userp);
    out->append(static_cast<const char*>(contents), size * nmemb);
    return size * nmemb;
}

std::string sanitize_token(const std::string& s) {
    std::string cleaned;
    cleaned.reserve(s.size());
    for (unsigned char ch : s) {
        if (ch >= 0x20 && ch != 0x7f) {
            cleaned.push_back(static_cast<char>(ch));
        }
    }
    while (!cleaned.empty() &&
           (cleaned.front() == ' ' || cleaned.front() == '\t' || cleaned.front() == '/')) {
        cleaned.erase(cleaned.begin());
    }
    while (!cleaned.empty() &&
           (cleaned.back() == ' ' || cleaned.back() == '\t' || cleaned.back() == '/')) {
        cleaned.pop_back();
    }
    return cleaned;
}

std::string read_stdin_if_piped() {
    if (isatty(STDIN_FILENO)) return "";
    std::ostringstream ss;
    ss << std::cin.rdbuf();
    std::string s = ss.str();
    if (s.size() > 32768) s.resize(32768);
    return s;
}

std::string load_api_key() {
    if (const char* env = std::getenv("GEMINI_API_KEY"); env && *env) {
        return sanitize_token(env);
    }
    const char* home = std::getenv("HOME");
    if (!home) return "";
    std::string path = std::string(home) + "/.config/curler/gemini.key";
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return "";
    std::string key;
    char buf[512];
    if (std::fgets(buf, sizeof(buf), f)) key = buf;
    std::fclose(f);
    return sanitize_token(key);
}

std::string limit_words(const std::string& text, int max_words) {
    if (max_words <= 0) return text;
    std::istringstream iss(text);
    std::ostringstream oss;
    std::string word;
    int count = 0;
    while (iss >> word) {
        if (count > 0) oss << ' ';
        oss << word;
        if (++count >= max_words) {
            oss << " ...";
            break;
        }
    }
    return oss.str();
}

std::string slice_lines(const std::string& text, int head, int tail) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) lines.push_back(line);

    size_t start = 0;
    size_t end = lines.size();

    if (head > 0 && static_cast<size_t>(head) < end) {
        end = static_cast<size_t>(head);
    }
    if (tail > 0 && static_cast<size_t>(tail) < (end - start)) {
        start = end - static_cast<size_t>(tail);
    }

    std::ostringstream oss;
    for (size_t i = start; i < end; ++i) {
        if (i > start) oss << '\n';
        oss << lines[i];
    }
    return oss.str();
}

bool looks_like_command(const std::string& line) {
    auto p = line.find_first_not_of(" \t");
    if (p == std::string::npos) return false;
    std::string t = line.substr(p);
    const char* prefixes[] = {
        "sudo ", "ip ", "nmcli ", "netplan ", "ifconfig ",
        "systemctl ", "curl ", "apt ", "ssh ", "journalctl "
    };
    for (const char* pre : prefixes) {
        if (t.rfind(pre, 0) == 0) return true;
    }
    return false;
}

void print_formatted(const std::string& text, bool commands_only, bool no_color) {
    std::istringstream iss(text);
    std::string line;
    bool in_fence = false;

    while (std::getline(iss, line)) {
        auto trimmed_pos = line.find_first_not_of(" \t");
        std::string trimmed = (trimmed_pos == std::string::npos) ? "" : line.substr(trimmed_pos);

        if (trimmed.rfind("```", 0) == 0) {
            in_fence = !in_fence;
            continue;
        }

        bool is_cmd = in_fence || looks_like_command(line);
        if (commands_only) {
            if (is_cmd && !trimmed.empty()) std::cout << trimmed << '\n';
            continue;
        }

        if (is_cmd && !no_color) {
            std::cout << "\033[1;32m" << line << "\033[0m\n";
        } else {
            std::cout << line << '\n';
        }
    }
}

void usage() {
    std::cerr
        << "Usage: curler [-m model] [-W words] [--head N] [--tail N] [--commands-only] [--no-color] [--debug-url] <prompt>\n"
        << "Env:   GEMINI_API_KEY = (or ~/.config/curler/gemini.key), HTTPS_PROXY / ALL_PROXY\n";
}

} // namespace

int main(int argc, char** argv) {
    std::string model = "gemini-3.5-flash-lite";
    int max_words = 0;
    int head_lines = 0;
    int tail_lines = 0;
    bool commands_only = false;
    bool no_color = false;
    bool debug_url = false;
    std::vector<std::string> prompt_parts;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-m" && i + 1 < argc) {
            model = argv[++i];
        } else if (arg == "-W" && i + 1 < argc) {
            max_words = std::stoi(argv[++i]);
        } else if (arg == "--head" && i + 1 < argc) {
            head_lines = std::stoi(argv[++i]);
        } else if (arg == "--tail" && i + 1 < argc) {
            tail_lines = std::stoi(argv[++i]);
        } else if (arg == "--commands-only") {
            commands_only = true;
        } else if (arg == "--no-color") {
            no_color = true;
        } else if (arg == "--debug-url") {
            debug_url = true;
        } else if (arg == "-h" || arg == "--help") {
            usage();
            return 0;
        } else {
            prompt_parts.push_back(arg);
        }
    }

    model = sanitize_token(model);
    if (model.empty()) {
        std::cerr << "Invalid model name\n";
        return 1;
    }

    std::string stdin_data = read_stdin_if_piped();
    std::string prompt;
    for (size_t i = 0; i < prompt_parts.size(); ++i) {
        if (i > 0) prompt += ' ';
        prompt += prompt_parts[i];
    }

    if (prompt.empty() && stdin_data.empty()) {
        usage();
    }

    std::string api_key = load_api_key();
    if (api_key.empty()) {
        std::cerr << "Missing GEMINI_API_KEY (or ~/.config/curler/gemini.key)\n";
        return 1;
    }

    std::string full_prompt =
        "Return a concise CLI troubleshooting answer with numbered steps and shell commands.\n";
    if (!stdin_data.empty()) {
        full_prompt += "Diagnostic output:\n" + stdin_data + "\n";
    }
    if (!prompt.empty()) {
        full_prompt += "Question: " + prompt + "\n";
    }
    TRACE_MSG("Full Prompt = " << full_prompt );
    
    json payload = {
        {"contents", {{
            {"parts", {{{"text", full_prompt}}}}
        }}}
    };
    std::string body = payload.dump();

    std::string url =
        "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent";

    if (debug_url) {
        const char* https_p = std::getenv("HTTPS_PROXY");
        const char* all_p = std::getenv("ALL_PROXY");
        std::cerr << "URL bytes: " << url.size() << " [" << url << "]\n"
                  << "HTTPS_PROXY: " << (https_p ? https_p : "(unset)") << "\n"
                  << "ALL_PROXY: " << (all_p ? all_p : "(unset)") << "\n";
    }

    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        std::cerr << "curl_global_init failed\n";
        return 1;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        curl_global_cleanup();
        return 1;
    }

    auto set_opt = [&](CURLoption opt, auto val, const char* name) -> bool {
        CURLcode rc = curl_easy_setopt(curl, opt, val);
        if (rc != CURLE_OK) {
            std::cerr << "setopt failed (" << name << "): " << curl_easy_strerror(rc) << "\n";
            return false;
        }
        return true;
    };

    std::string header_key = "x-goog-api-key: " + api_key;
    std::string response;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, header_key.c_str());

    bool opts_ok =
        (!debug_url || set_opt(CURLOPT_VERBOSE, 1L, "CURLOPT_VERBOSE")) &&
        set_opt(CURLOPT_URL, url.c_str(), "CURLOPT_URL") &&
        set_opt(CURLOPT_HTTPHEADER, headers, "CURLOPT_HTTPHEADER") &&
        set_opt(CURLOPT_POSTFIELDS, body.c_str(), "CURLOPT_POSTFIELDS") &&
        set_opt(CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()), "CURLOPT_POSTFIELDSIZE") &&
        set_opt(CURLOPT_WRITEFUNCTION, write_cb, "CURLOPT_WRITEFUNCTION") &&
        set_opt(CURLOPT_WRITEDATA, &response, "CURLOPT_WRITEDATA") &&
        set_opt(CURLOPT_CONNECTTIMEOUT, 10L, "CURLOPT_CONNECTTIMEOUT") &&
        set_opt(CURLOPT_TIMEOUT, 30L, "CURLOPT_TIMEOUT");

    CURLcode res = CURLE_FAILED_INIT;
    long http_code = 0;
    if (opts_ok) {
        res = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    curl_global_cleanup();

    if (!opts_ok) {
        return 1;
    }

    if (res != CURLE_OK) {
        std::cerr << "curl error: " << curl_easy_strerror(res) << "\n";
        return 1;
    }

    try {
        auto j = json::parse(response);
        if (http_code < 200 || http_code >= 300) {
            std::cerr << "API error (" << http_code << "): " << j.dump(2) << "\n";
            return 1;
        }
        std::string out_text;
        if (j.contains("candidates") && j["candidates"].is_array()) {
            for (const auto& cand : j["candidates"]) {
                if (cand.contains("content") && cand["content"].contains("parts")) {
                    for (const auto& part : cand["content"]["parts"]) {
                        if (part.contains("text") && part["text"].is_string()) {
                            out_text += part["text"].get<std::string>();
                        }
                    }
                }
            }
        }
        out_text = limit_words(out_text, max_words);
        out_text = slice_lines(out_text, head_lines, tail_lines);
        print_formatted(out_text, commands_only, no_color);
    } catch (const std::exception& e) {
        std::cerr << "Parse error: " << e.what() << "\nRaw: " << response << "\n";
        return 1;
    }

    return 0;
}


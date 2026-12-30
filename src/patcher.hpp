#pragma once
#include <filesystem>
#include <string>

namespace bg {
struct InstallPaths {
    std::filesystem::path source, target, bundle;
};
struct Report {
    std::wstring heading, detail;
    bool patched=false, canApply=false, canRestore=false, error=false, needsUpdate=false;
};
void discover(InstallPaths& paths);
Report inspect(const InstallPaths& paths);
void change(const InstallPaths& paths, bool apply);
int patchWindow(InstallPaths paths);
}

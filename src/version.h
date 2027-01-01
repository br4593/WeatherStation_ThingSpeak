#ifndef VERSION_H
#define VERSION_H

// The number comes from the VERSION file, the commit from Git. See tools/build_info.py.
extern const char k_szVersion[]; // 1.0.0
extern const char k_szBuild[];   // the Git commit, with ", modified" for uncommitted changes

#endif // VERSION_H

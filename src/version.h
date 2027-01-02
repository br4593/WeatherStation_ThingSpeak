#ifndef VERSION_H
#define VERSION_H

// The number comes from the VERSION file, the commit from Git. See tools/build_info.py.
extern const char k_szVersion[]; // 1.0.0
extern const char k_szBuild[];   // the Git commit, with ", modified" for uncommitted changes
extern const char k_szBuildDate[]; // when it was built, 2027-01-31

#endif // VERSION_H

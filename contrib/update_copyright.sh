#!/bin/bash

# This script will search all copyrights dates from source files, and update these if
# the file has been modified at a later date.
# Only notices with a single year are updated; other forms (year lists or ranges)
# are reported so they can be edited manually.
# The project-wide notices (LICENSE and the daemon's copyright string in
# CMakeLists.txt) cover a range of years, whose end is set to the current year.

if [ ! -f include/freeDiameter/libfdcore.h ];
then echo "This script must be run from the source top directory"
exit 1;
fi;

# The working copy below is a clone, which only contains committed changes.
if ! git diff --quiet HEAD;
then echo "The working tree has uncommitted changes, commit or stash them first"
exit 1;
fi;

COMMIT_MSG="Updated copyright information"
NOTICE='Copyright \(c\) 20[0-9]{2}, WIDE Project and NICT'
PROJECT_FILES="LICENSE CMakeLists.txt"

# Create a clean working copy
WORKDIR=`mktemp -d up_cop.XXXXXXX` || exit 1
git clone -q . $WORKDIR/fD || exit 1
pushd $WORKDIR/fD > /dev/null || exit 1

# Notices that do not have the expected form
git grep -lIE 'Copyright \(c\) .*WIDE Project and NICT' | sort > ../all.list
git grep -lIE "$NOTICE" | sort > ../single.list
for SRC_FILE in `comm -23 ../all.list ../single.list | grep -vxF "LICENSE"`;
do echo "Skipping $SRC_FILE: copyright is not a single year, update it manually if needed";
done

# Now, for each file with a copyright
git grep -lIE -z "$NOTICE" | while IFS= read -r -d '' SRC_FILE;
do
# Ignore previous runs of this script, otherwise they would be seen as modifications
GIT_YEAR=`git log -1 --invert-grep --grep="^$COMMIT_MSG" --pretty=%cd --date=format:%Y -- "$SRC_FILE"`
CPY_YEAR=`grep -m1 -oE "$NOTICE" "$SRC_FILE" | grep -oE '20[0-9]{2}'`
if [ -n "$GIT_YEAR" ] && [ "$GIT_YEAR" -gt "$CPY_YEAR" ];
then
echo "Updating copyright $CPY_YEAR -> $GIT_YEAR in $SRC_FILE";
sed -E -i -e "s/(Copyright \(c\) )$CPY_YEAR(, WIDE Project and NICT)/\1$GIT_YEAR\2/" "$SRC_FILE"
fi;
done

# Project-wide notices: "Copyright (c) FIRST-LAST, WIDE Project ..."
YEAR=`date +%Y`
sed -E -i -e "s/(Copyright \(c\) 20[0-9]{2})-20[0-9]{2}(, WIDE Project)/\1-$YEAR\2/" $PROJECT_FILES

git status --short
git add -u
if git diff --cached --quiet;
then echo "No copyright to update"
popd > /dev/null
rm -rf $WORKDIR
exit 0;
fi;
git commit -q -m"$COMMIT_MSG"
popd > /dev/null
if git pull -q --ff-only $WORKDIR/fD;
then rm -rf $WORKDIR
else echo "Failed to import the changes, they are kept in $WORKDIR/fD"
exit 1;
fi;

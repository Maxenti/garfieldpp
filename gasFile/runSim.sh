#!/bin/sh
source /cvmfs/sft.cern.ch/lcg/views/LCG_104c/x86_64-el9-gcc13-opt/setup.sh
export GARFIELD_HOME=/afs/cern.ch/user/g/giakov/work/garfieldpp
source /afs/cern.ch/user/g/giakov/work/garfieldpp/install/share/Garfield/setupGarfield.sh
cd /afs/cern.ch/user/g/giakov/work/gpp/GasFileBatch/build
./gasfile_he_iso

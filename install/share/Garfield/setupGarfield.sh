# Setup a minimal environment to build and run the examples

export GARFIELD_INSTALL=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/install
export CMAKE_PREFIX_PATH=/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/install:$CMAKE_PREFIX_PATH
export HEED_DATABASE=$GARFIELD_INSTALL/share/Heed/database
export LD_LIBRARY_PATH=$GARFIELD_INSTALL/lib64:$LD_LIBRARY_PATH
export PYTHONPATH=$GARFIELD_INSTALL/lib64/python3.9/site-packages/:$PYTHONPATH

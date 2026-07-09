# Setup a minimal environment to build and run the examples

setenv GARFIELD_INSTALL /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/install
setenv CMAKE_PREFIX_PATH /afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/install:${CMAKE_PREFIX_PATH}
setenv HEED_DATABASE ${GARFIELD_INSTALL}/share/Heed/database
setenv LD_LIBRARY_PATH ${GARFIELD_INSTALL}/lib64:${LD_LIBRARY_PATH}
setenv PYTHONPATH ${GARFIELD_INSTALL}/lib64/python3.9/site-packages/:${PYTHONPATH}

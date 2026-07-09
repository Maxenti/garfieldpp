#include <iostream>

#include <TCanvas.h>
#include <TROOT.h>
#include <TApplication.h>

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/FundamentalConstants.hh"

using namespace Garfield;

int main(int argc, char * argv[]) {
    
    // TApplication app("app", &argc, argv);
    
    const double pressure = 1*760.;
    const double temperature = 293.15;
    
    // Setup the gas.
    MediumMagboltz* gas = new MediumMagboltz();
    gas->SetTemperature(temperature);
    gas->SetPressure(pressure);
    gas->SetComposition("he", 90. , "ic4h10", 10.);
    
    // Set the field range to be covered by the gas table.
    const int nFields = 20;
    const double emin = 100.;
    const double emax = 100000.;
    const double bmin = 0.0;
    const double bmax = 1.0;
    const double nb = 10.;
    const double amin = 0.;
    const double amax = 1.57079632679489656;
    const double na = 4.;
    
    // Flag to request logarithmic spacing.
    const bool useLog = true;
    gas->SetFieldGrid(emin, emax, nFields, useLog, bmin,bmax,nb,amin,amax,na);
    
    const int ncoll = 10;
    // Switch on debugging to print the Magboltz output.
    gas->EnableDebugging();
    // Run Magboltz to generate the gas table.
    
//    
//    const double rPenning = 0.51;
//    const double lambdaPenning = 0.;
    //gas->EnablePenningTransfer(rPenning, lambdaPenning, "ar");
    gas->EnablePenningTransfer();
    // Load the ion mobilities.
    gas->LoadIonMobility("/afs/cern.ch/user/c/cglenn/FCCWork/garfieldpp/Data/IonMobility_He+_He.txt");
    
    gas->GenerateGasTable(ncoll,true);
    //gas->DisableDebugging();
    
    
    // Save the table.
    gas->WriteGasFile("/tmp/giakov/he_90_iso_10.gas");
    
    // app.Run(kTRUE);
    
}

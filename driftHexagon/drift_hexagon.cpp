#include <iostream>
#include <fstream>
#include <cmath>
#include "TSystem.h"

#include <TCanvas.h>
#include <TROOT.h>
#include <TApplication.h>
#include <TH2D.h>
#include <TF1.h>
#include <TLegend.h>
#include <TMath.h>
#include "TBranch.h"
#include "TTree.h"
#include "TFile.h"
#include "Garfield/MediumMagboltz.hh"
#include "Garfield/FundamentalConstants.hh"
#include "Garfield/ComponentAnalyticField.hh"
#include "Garfield/ComponentAnsys123.hh"
#include "Garfield/GeometrySimple.hh"
#include "Garfield/SolidTube.hh"
#include "Garfield/SolidBox.hh"
#include "Garfield/ViewField.hh"
#include "Garfield/ViewDrift.hh"
#include "Garfield/ViewCell.hh"
#include "Garfield/ViewFEMesh.hh"
#include "Garfield/Sensor.hh"
#include "Garfield/AvalancheMicroscopic.hh"
#include "Garfield/AvalancheMC.hh"
#include "Garfield/Random.hh"
#include "Garfield/Plotting.hh"
#include "Garfield/ComponentAnsys123.hh"
#include "Garfield/ViewGeometry.hh"
#include "Garfield/ViewFEMesh.hh"
#include "Garfield/ViewSignal.hh"
#include "Garfield/Plotting.hh"
#include "Garfield/TrackHeed.hh"
#include "Garfield/DriftLineRKF.hh"
#include <TSpectrum.h>
#include <TSpectrum2.h>
#include <TSpectrum3.h>
#include <TRandom.h>
#include "Garfield/PlottingEngine.hh"

const int nEvents = 1; // Number of events to simulate
using namespace Garfield;
using namespace std;

bool plotFieldLines = true;
bool plotting = true;
int main(int argc, char * argv[]) {
    TApplication app("app", &argc, argv);
    gRandom->SetSeed(1);//always the same random numbers !!!
    
    //------------------- Histograming ----------------------------------------
    TH1F* hElectronsPerCluster = new TH1F("hElectronsPerCluster", "Number of electrons per Cluster",300, 0, 300);
    TH1F* hElectronsPerTrack = new TH1F("hElectronsPerTrack", "Number of electrons per track",200, 0, 800);
    TH1F* hClusters = new TH1F("hClusters", "Number of Primary ionizations",300, 0, 300);
    TH1F* hElectronsAvalanche = new TH1F("hElectronsAvalanche", "Number of electrons in avalanche",500, 0., 50000.);
    hClusters->GetXaxis()->SetTitle("number of cluster per cm");

    TH1F* hElectrons = new TH1F("hElectrons", "Number of electrons", 200, 0, 200);
    TH1F* hEdep = new TH1F("hEdep", "Energy Loss", 100, 0., 10.);
    TH1F* hClusterSize = new TH1F("hClusterSize", "Cluster size", 100, 0.5, 100.5);
    hElectrons->GetXaxis()->SetTitle("number of electrons");
    hEdep->GetXaxis()->SetTitle("energy loss [keV]");
    hClusterSize->GetXaxis()->SetTitle("electrons / cluster");

    // --------------------------------- Setup the gas ------------------------------------------------------------
    MediumMagboltz* gas = new MediumMagboltz();
    gas->LoadGasFile("../ar_93_co2_7.gas");
    gas->EnableDebugging();
    gas->Initialise();
    gas->DisableDebugging();
    const Char_t *path = gSystem->ExpandPathName("$GARFIELD_HOME/Data/IonMobility_Ar+_Ar.txt");
    gas->LoadIonMobility(path);
    delete path;
    
    
    // --------------------------------- Setup Geometry & field -------------------------------------------------------
    const double cellSizeX = 13.96;       // cell 12.5:14 mm
    const double cellSizeY = 13.8;
    const double cellSizeZ = 30;

    GeometrySimple* geo = new GeometrySimple();
    SolidBox* box = new SolidBox(0., 0., 0., (cellSizeX+0.1)/2., (cellSizeY+0.15)/2., cellSizeZ);
    // Add the solid to the geometry, together with the medium inside.
    geo->AddSolid(box, gas);
    
    ComponentAnalyticField* cmp = new ComponentAnalyticField();
    cmp->SetMedium(gas);
    
    const double senseWireDiameter = 27.e-4;     // 20μm sense wire [cm]
    const double fieldWireDiameter = 40.e-4;     // 40μm field wire [cm]
    
    const double senseVoltage = 1000.;
    const double fieldVoltage = -1000.;
    // add the sense wire in the middle
    cmp->AddWire(0, 0, senseWireDiameter, senseVoltage, "s0");

    // add sense wires above and below the middle sense wire
    //cmp->AddWire(0, +1.*cellSizeY/4., senseWireDiameter, senseVoltage, "s1");
    //cmp->AddWire(0, -1.*cellSizeY/4., senseWireDiameter, senseVoltage, "s2");
    //cmp->AddWire(0, +1.*cellSizeY/2., senseWireDiameter, senseVoltage, "s3");
    //cmp->AddWire(0, -1.*cellSizeY/2., senseWireDiameter, senseVoltage, "s4");

    // add field on right side of the sense wire (make 2 per sense wires maybe?)
    cmp->AddWire(+1.*cellSizeX/2., -1.*cellSizeY/2, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., -3.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., -1.*cellSizeY/4, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., -1.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., 0, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., +1.*cellSizeY/2, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., +3.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., +1.*cellSizeY/4, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(+1.*cellSizeX/2., +1.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");

    // add field on left side of the sense wire (make 2 per sense wires maybe?)
    cmp->AddWire(-1.*cellSizeX/2., -1.*cellSizeY/2, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., -3.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., -1.*cellSizeY/4, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., -1.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., 0, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., +1.*cellSizeY/2, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., +3.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., +1.*cellSizeY/4, fieldWireDiameter, fieldVoltage, "f1");
    cmp->AddWire(-1.*cellSizeX/2., +1.*cellSizeY/8, fieldWireDiameter, fieldVoltage, "f1");
    
    
    cmp->PrintCell();

    // Plot the potential.
    ViewField* fieldView = new ViewField();
    fieldView->SetComponent(cmp);
    fieldView->SetArea(-1*(cellSizeX+0.1)/2., -1*(cellSizeY+0.15)/2., (cellSizeX+0.1)/2., (cellSizeY+0.15)/2.);
    TCanvas c1("c1", "", 600, 600);
    fieldView->SetCanvas(&c1);
    fieldView->PlotContour();
    
    ViewCell* cellView = new ViewCell();
    cellView->SetComponent(cmp);
    cellView->SetCanvas(fieldView->GetCanvas());
    cellView->SetArea(-1*(cellSizeX+0.1)/2., -1*(cellSizeY+0.15)/2., (cellSizeX+0.1)/2., (cellSizeY+0.15)/2.);
    
    
    TCanvas c2("c2", "", 600, 600);
    fieldView->SetCanvas(&c2);

    std::vector<double> xf;
    std::vector<double> yf;
    std::vector<double> zf;
    const double dx = 0.1 * cellSizeX;
    const double dy = 0.1 * cellSizeY;

    if(plotFieldLines){
        for(double i=-1*cellSizeY/2-dy ;i<=cellSizeY/2.+dy ;i=i+0.01){
            fieldView->EqualFluxIntervals(-1*cellSizeX/2. - dx, i, 0., cellSizeX/2. + dx, i, 0., xf, yf,zf, 40);
            //        fieldView->PlotFieldLines(xf, yf, zf, true, false);
        }
        for(double i=-1*cellSizeX/2-dx ;i<=cellSizeX/2.+dx ;i=i+0.01){
            fieldView->EqualFluxIntervals(i, -1*cellSizeY/2. - dx, 0., i, cellSizeX/2. + dx, 0., xf, yf,zf, 40);
            //        fieldView->PlotFieldLines(xf, yf, zf, true, false);
        }
        fieldView->PlotFieldLines(xf, yf, zf, true, true);
        
        cellView->SetCanvas(fieldView->GetCanvas());
        cellView->Plot2d();
        
        c1.SaveAs("../field_potential.pdf");
        c2.SaveAs("../field_lines.pdf");
    }
    
    
    // --------------------------------- Setup sensor ----------------------------------------------------
    Sensor* sensor0 = new Sensor();
    sensor0->AddComponent(cmp);
    sensor0->AddElectrode(cmp, "s0");
    //sensor0->AddElectrode(cmp, "s1");
    //sensor0->AddElectrode(cmp, "s2");
    //sensor0->AddElectrode(cmp, "s3");
    //sensor0->AddElectrode(cmp, "s4");

    //Sensor* sensor1 = new Sensor();
    //sensor1->AddComponent(cmp);
    //sensor1->AddElectrode(cmp, "s1");

    //Sensor* sensor2 = new Sensor();
    //sensor2->AddComponent(cmp);
    //sensor2->AddElectrode(cmp, "s2");

    //Sensor* sensor3 = new Sensor();
    //sensor3->AddComponent(cmp);
    //sensor3->AddElectrode(cmp, "s3");

    //Sensor* sensor4 = new Sensor();
    //sensor4->AddComponent(cmp);
    //sensor4->AddElectrode(cmp, "s4");

    //// -----------------------------------------------------------------------------------
    const double tMin = 0.;
    const double tMax = 500.;
    const double tStep = 1;
    const int nTimeBins = int((tMax - tMin) / tStep);
    sensor0->SetTimeWindow(0., tStep, nTimeBins);
    sensor0->SetArea(-1*(cellSizeX+0.1)/2., -1*(cellSizeY+0.15)/2., -1*cellSizeZ/2., (cellSizeX+0.1)/2., (cellSizeY+0.15)/2., +1*cellSizeZ/2.);
    sensor0->ClearSignal();
    
    TH1D *hSignal = new TH1D("hSignal", "hSignal", nTimeBins, tMin, tMax);
    hSignal->GetXaxis()->SetTitle("time [ns]");
    hSignal->GetYaxis()->SetTitle("signal [fC / ns]");
    
    TCanvas* cellCanvas = new TCanvas();
    cellView->SetCanvas(cellCanvas);
    cellCanvas->Update();
    
    ViewDrift* viewdrift = new ViewDrift();
    viewdrift->SetArea(-1*(cellSizeX+0.1)/2., -1*(cellSizeY+0.15)/2., (cellSizeX+0.1)/2., (cellSizeY+0.15)/2.);
    viewdrift->SetClusterMarkerSize(1);
    viewdrift->EnableClusterMarkers(true);
    viewdrift->SetColourExcitations(kGreen);
    viewdrift->SetColourAttachments(kRed);

    viewdrift->SetCollisionMarkerSize(1);
    viewdrift->SetCanvas(cellCanvas);
    
    
    ViewSignal* signalView0 = new ViewSignal();
    signalView0->SetSensor(sensor0);
    // --------------------------------- Heed Track ----------------------------------------------------
    // Track class
    const double momentum = 1.e+09; // eV/c
    TrackHeed* track = new TrackHeed();
    track->SetParticle("mu-");
    track->SetMomentum(momentum);
    track->SetSensor(sensor0);
    track->EnableElectricField();
    track->EnablePlotting(viewdrift);
    track->EnableDeltaElectronTransport();
    constexpr bool verbose = false;
    track->Initialise(gas, verbose);
    // electrons
    AvalancheMC* aval = new AvalancheMC();
    
    // IONS
    AvalancheMC* ions = new AvalancheMC();
    ions->SetSensor(sensor0);
    ions->SetDistanceSteps(0.001);
    ions->EnableSignalCalculation();
    ions->EnableInducedChargeCalculation();
    ions->EnablePlotting(viewdrift);
    // Electrons
    aval->SetSensor(sensor0);
    aval->EnableAttachment();
    aval->EnableMultiplication(1);
    // Switch on signal calculation.
    aval->EnableSignalCalculation();
    aval->EnablePlotting(viewdrift);
    
    TH1F* hSignalElectrons[nEvents];
    vector<double> electronsTime, electronsPosition, electronsGain;
    TFile *f = new TFile("../output.root", "recreate");

    for (int i = 0; i < nEvents; ++i) {
        hSignalElectrons[i] = new TH1F(Form("hSignalElectrons_%d",i), Form("hSignalElectrons_%d",i),800, 0., 3200);
        
        std::cout << "%%%%%%%%%%%%%%%%%        Event: " << i<<  "        %%%%%%%%%%%%%%%%%"<<  std::endl;
        viewdrift->Clear();
        sensor0->ClearSignal();
        sensor0->NewSignal();
        
        electronsTime.clear();
        electronsPosition.clear();
        electronsGain.clear();
        // Initial position and direction
        
        // Location of track
        double x0 = gRandom->Uniform(-cellSizeX/2.+0.05, cellSizeX/2. -0.05);
        //double x0 = -0.01;
        double y0 = -cellSizeY/2.;
        double z0 = 0.;
        double t0 = 0.;
        double totalTrackLength = cellSizeY;
//
        bool trackBool = track->NewTrack(x0, y0, z0, tMin, 0., 1., 0.);
        // Total energy loss along the track
       
        if(trackBool){
            // Loop Over clusters
            int nClusters=0;
            int nElectrons=0;
            // Cluster
            double xc, yc, zc, tc, ec, extra;
            int nc=0;
            double esum = 0.;
            // Total number of electrons produced along the track
            int nsum = 0;
            // Loop over the clusters.
            for (const auto& cluster : track->GetClusters()) {
                nClusters++;
                esum += cluster.energy;
                nsum += cluster.electrons.size();
                hClusterSize->Fill(cluster.electrons.size());
                for (const auto& electron : cluster.electrons) {
                    aval->DriftElectron(electron.x, electron.y, electron.z, electron.t);
                    unsigned int ne, ni = 0;
                }
            }
            hClusters->Fill(nClusters/cellSizeY);
            hElectrons->Fill(nsum);
            hEdep->Fill(esum * 1.e-3);
            
        }

        if (plotting) {
            signalView0->PlotSignal("s0");
            cmp->PlotCell(cellCanvas);
            cmp->PrintCell();
            // Then plot drift lines and track
            constexpr bool twod = true;
            constexpr bool drawaxis = true;
            viewdrift->Plot(twod, drawaxis);
            cellCanvas->Modified();
            cellCanvas->Update();
            cellCanvas->SaveAs(Form("../events/event_%d.pdf", i));
            cout<<"hit enter"<<endl;
            getchar();
        }
    }
    hElectronsAvalanche->Write();
    hClusters->Write();
    hElectronsPerTrack->Write();
    hClusterSize->Write();
    hEdep->Write();
    hElectrons->Write();
    f->Close();

    cout<<"*********** END of Process **************"<<endl;

    app.Run(kTRUE);
    
}

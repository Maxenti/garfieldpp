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

using namespace Garfield;
using namespace std;

bool debug = false;
bool debugElx = false;
bool driftIons = true;
bool PlottingBool=false;
bool runCalibration=false;
bool runAnalysis=true;
const int nEvents = 100;
bool histograming = true;

double timeSlopeCalibration=1;
double timeOffsetCalibration=0;

double p0Calib=0;
double p1Calib=0;
double p2Calib=0;
double p3Calib=0;

inline double fitPol(double *x, double *par)
{
    if (x[0] >= 0.5) {
        TF1::RejectPoint();
        //return 0;
    }
    return (par[0]*x[0]+par[1]);
}


double polyaFun(Double_t *x , Double_t *par)
{
    // x is x[0]
    // par[0] - theta
    // par[1] - Norm
    // par[2] - Rel Gain
    return par[1]*((TMath::Power(par[0]+1,par[0]+1))/(TMath::Gamma(par[0]+1)))*TMath::Power(x[0]/par[2],par[0])*TMath::Exp(-(par[0]+1)*(x[0]/par[2]));
} // end of poya function

double vmmResponse(vector<double> electronsTime, vector<double> electronsGain, double &slope, double electronicsThreshold, double &amplitudeFirstPeak){
    TH1D *response = new TH1D("response","VMM response",5000,0,500);
    
    
    response->Reset();
    double PeakingTime = 25.;
    double thresh = 0.05;
    double a = (PeakingTime*(10^-9))/1.5;
    double pole0 = 1.263/a;  // real pole
    double Re_pole1 = 1.149/a;
    double Im_pole1 = -0.786/a; //complex pole
    double K0 = 1.584;
    double Re_K1 = -0.792;
    double Im_K1 = -0.115;
    double pole1_square = Re_pole1*Re_pole1 + Im_pole1*Im_pole1;
    double K1_abs = TMath::Sqrt(Re_K1*Re_K1 + Im_K1*Im_K1);
    double argK1 = TMath::ATan2(Im_K1, Re_K1);
    if(debugElx)
        cout<<"####################  Starting VMM responce with size of electrons: "<<electronsTime.size()<<"    ####################"<<endl;
    double t,st,timeStep;
    timeStep=0.1;
    for (Int_t i=0; i<electronsTime.size(); i++) {
        if(debugElx)
            cout<<"#        electrons with time: "<<electronsTime[i]<<", and gain: "<<electronsGain[i]<<endl;
        for(double ti=electronsTime[i];ti<=500;ti=ti+timeStep){
            t = (ti-electronsTime[i])*(10^-9);
            st = electronsGain[i]* TMath::Power(a,3)*pole0*pole1_square*((K0*TMath::Exp(-t*pole0))+(2.*K1_abs*TMath::Exp(-t*Re_pole1)*cos(-t*Im_pole1+argK1)));
            response->Fill(ti,st);
        }
    }
    double timeAboveThr = response->GetXaxis()->GetBinCenter(response->FindFirstBinAbove(electronicsThreshold));
    
    TF1 *polFit = new TF1("polFit","pol1",0,500);
    polFit->SetLineColor(kRed);
    response->Fit("polFit","QR","",timeAboveThr,timeAboveThr+2.);
    slope = polFit->GetParameter(1);
    if(debug)
        cout<<"         Threshold found: "<< timeAboveThr <<endl;
    
    
    // peak finder
    TSpectrum *s = new TSpectrum(10,1); //Spectrum for the peaks detection
    double tFromFirstPeak = 50000;
    Int_t nfound = s->Search(response,1,"nobackground,goff");
    Double_t *xpeaks = s->GetPositionX();
    for(int j = 0;j<nfound;j++){
        if(response->GetBinContent(response->FindBin(xpeaks[j]))<electronicsThreshold){
            continue;
        }
        if(tFromFirstPeak>xpeaks[j])
            tFromFirstPeak = xpeaks[j];
    }
    int binFromFirstPeak = response->FindBin(tFromFirstPeak);
    amplitudeFirstPeak = response->GetBinContent(binFromFirstPeak);
    
    if(debugElx){
        TCanvas *responseCanvas = new TCanvas("responseCanvas","Response",600,600);
        responseCanvas->cd();
        response->Draw("C");
        cout<<"Plotting histogram with first peak:"<<tFromFirstPeak<<", slope: "<<slope <<", amplitude at first peak: "<<amplitudeFirstPeak<<", Hit enter"<<endl;
        responseCanvas->Update();
        getchar();
        delete responseCanvas;
    }
    delete response,polFit;
    return timeAboveThr;
}

void findMinimum(vector<double> electronsTime, vector<double> electronsPosition, double &minTime, double &minTimeElPosition){
    minTime=2000000;
    for (size_t j=0; j<electronsTime.size(); j++) {
        if (electronsTime.at(j)<minTime) {
            minTime = electronsTime.at(j);
            minTimeElPosition = electronsPosition.at(j);
        }
    }
}


int main(int argc, char * argv[]) {
    TH1F* hElectronsPerCluster = new TH1F("hElectronsPerCluster", "Number of electrons per Cluster",300, 0, 300);
    TH1F* hElectronsPerTrack = new TH1F("hElectronsPerTrack", "Number of electrons per track",200, 0, 800);
    TH1F* hClusters = new TH1F("hClusters", "Number of Clusters",300, 0, 300);
    TH2D *rtRelationRaw = new TH2D("rtRelationRaw","r - t relation for Raw minimum drift time",100,0,1,200,0,200);
    TH2D *rtRelationRawPerp = new TH2D("rtRelationRawPerp","r - t relation for Raw minimum drift time (perpendicular)",100,0,1,200,0,200);
    TH2D *trRelationRawPerp = new TH2D("trRelationRawPerp","t - r relation for Raw minimum drift time (perpendicular)",200,0,200,100,0,1);
    TH2D *rtRelationRawAll = new TH2D("rtRelationRawAll","r - t relation for Raw drift time",100,0,1,200,0,200);
    TH1F* timeDistFirst = new TH1F("timeDistFirst", "Time Distribution of the first electron",200, -250, 250);
    TH1F* timeResThr = new TH1F("timeResThr", "Time Resolution with VMM threshold",100, -50, 50);
    TH1F* timeResThrCalib = new TH1F("timeResThrCalib", "Time Resolution with VMM threshold",100, -50, 50);
    TH1F* posRes = new TH1F("posRes", "Position Resolution with VMM threshold",200, -0.2, 0.2);
    TH2D *posResVSR = new TH2D("posResVSR","r - t relation for Raw minimum drift time",100,0,1,100,0,0.2);
    TH2D *slopeVStime = new TH2D("slopeVStime","slopeVStime",1000,0,500000,1000,0,5);
    TH1F* hElectrons = new TH1F("hElectrons", "Number of electrons",500, 0., 50000.);
    TH1F* hSignalElectrons[nEvents];

    slopeVStime->SetMarkerStyle(22);
    slopeVStime->SetMarkerSize(1.);
    slopeVStime->GetYaxis()->SetTitle("time to pulse");
    slopeVStime->GetXaxis()->SetTitle("amplitude");
    slopeVStime->GetYaxis()->SetTitleOffset(1.6);
    
    posResVSR->SetMarkerStyle(22);
    posResVSR->SetMarkerSize(1.2);
    posResVSR->GetYaxis()->SetTitle("resolution");
    posResVSR->GetXaxis()->SetTitle("electron distance (r) [cm]");
    posResVSR->GetYaxis()->SetTitleOffset(1.6);
    
    rtRelationRaw->SetMarkerStyle(22);
    rtRelationRaw->SetMarkerSize(1.2);
    rtRelationRaw->GetXaxis()->SetTitle("electron distance (r) [cm]");
    rtRelationRaw->GetYaxis()->SetTitle("earlier drift time");
    rtRelationRaw->GetYaxis()->SetTitleOffset(1.6);
    
    rtRelationRawPerp->SetMarkerStyle(22);
    rtRelationRawPerp->SetMarkerSize(1.2);
    rtRelationRawPerp->GetXaxis()->SetTitle("electron perpendicular distance (r) [cm]");
    rtRelationRawPerp->GetYaxis()->SetTitle("earlier drift time");
    rtRelationRawPerp->GetYaxis()->SetTitleOffset(1.6);
    
    trRelationRawPerp->SetMarkerStyle(22);
    trRelationRawPerp->SetMarkerSize(1.2);
    trRelationRawPerp->GetYaxis()->SetTitle("electron perpendicular distance (r) [cm]");
    trRelationRawPerp->GetXaxis()->SetTitle("earlier drift time");
    trRelationRawPerp->GetYaxis()->SetTitleOffset(1.6);
    
    rtRelationRawAll->SetMarkerStyle(22);
    rtRelationRawAll->SetMarkerSize(1.2);
    rtRelationRawAll->GetXaxis()->SetTitle("radius [cm]");
    rtRelationRawAll->GetYaxis()->SetTitle("drift time");
    rtRelationRawAll->GetYaxis()->SetTitleOffset(1.6);
    
    timeDistFirst->GetXaxis()->SetTitle("time [ns]");
    timeResThr->GetXaxis()->SetTitle("time from threshold - time of the first electron[ns]");
    timeResThrCalib->GetXaxis()->SetTitle("time from threshold Calibrated - time of the first electron[ns]");

    gRandom->SetSeed(1);//always the same random numbers !!!
    
    
    TApplication app("app", &argc, argv);
//    Garfield::PlottingEngine::SetDefaultStyle();
    TH1::StatOverflows(kTRUE);
    
    // ---------------------------------- Run Calibration on VMM --------------------------------------------
    if(runCalibration){
        vector<double> time,gain;
        time.clear();gain.clear();
        double slope, threshold;
        double amplitudeFirstPeak;
        threshold=500;
        for(int i=1;i<=nEvents;i++){
            time.push_back(20.);
            gain.push_back(10000.);
            double timeAtThreshold = vmmResponse(time,gain,slope,threshold, amplitudeFirstPeak);
            slopeVStime->Fill(amplitudeFirstPeak, timeAtThreshold-20.);
        }
        TCanvas* calibCanvas = new TCanvas("calibCanvas","calibCanvas",600,600);
        TF1 *calibFunction = new TF1("calibFunction","[0]*([1]/(x))+[2]-[3]*TMath::Log10(x)",0,400000);
        calibFunction->SetLineColor(kRed);
        slopeVStime->Fit("calibFunction");
        slopeVStime->Fit("calibFunction");

        p0Calib=calibFunction->GetParameter(0);
        p1Calib=calibFunction->GetParameter(1);
        p2Calib=calibFunction->GetParameter(2);
        p3Calib=calibFunction->GetParameter(3);

        slopeVStime->Draw();
        calibCanvas->Update();
        cout<<" Calibration Done, hit enter"<<endl;
    }
    TFile *f = new TFile("output.root", "recreate");

    if(runAnalysis){
        // --------------------------------- Setup the gas ------------------------------------------------------------
        MediumMagboltz* gas = new MediumMagboltz();
        gas->LoadGasFile("../ar_93_co2_7.gas");
        gas->EnableDebugging();
        gas->Initialise();
        gas->DisableDebugging();
        const Char_t *path = gSystem->ExpandPathName("$GARFIELD_HOME/Data/IonMobility_Ar+_Ar.txt");
        gas->LoadIonMobility(path);
        delete path;
        
        // --------------------------------- Setup geometry ------------------------------------------------------------
        // Setup Geometry
        // Wire radius [cm]
        const double rWire = 25.e-4;
        // Outer radius of the tube [cm]
        const double rTube = 1.5;
        // Half-length of the tube [cm]
        const double lTube = 10.;
        GeometrySimple* geo = new GeometrySimple();
        // Make a tube (centered at the origin, inner radius: rWire, outer radius: rTube).
        SolidTube* tube = new SolidTube(0., 0., 0., rWire, rTube, lTube);
        // Add the solid to the geometry, together with the medium inside.
        geo->AddSolid(tube, gas);
        
        // --------------------------------- Setup the field ------------------------------------------------------------
        ComponentAnalyticField* cmp = new ComponentAnalyticField();
        cmp->SetGeometry(geo);
        // Voltages
        const double vWire = 3080.0;
        const double vTube =    0.;
        // Add the wire in the center.
        cmp->AddWire(0., 0., 2 * rWire, vWire, "s");
        // Add the tube.
        cmp->AddTube(rTube, vTube, 0, "t");
        cmp->AddReadout("s");
        
        
        
        
        // --------------------------------- Setup sensor ----------------------------------------------------
        Sensor* sensor = new Sensor();
        sensor->AddComponent(cmp);
        sensor->AddElectrode(cmp, "s");
        
        const double tMin = 0.;
        const double tMax = 1200.;
        const double tStep = 0.5;
        const int nTimeBins = int((tMax - tMin) / tStep);
        sensor->SetArea(-rTube, -rTube, -rTube, rTube, rTube, rTube);
        sensor->SetTimeWindow(0., tStep, nTimeBins);
        sensor->ClearSignal();
        
        TH1D *hSignal = new TH1D("hSignal", "hSignal", nTimeBins, tMin, tMax);
//        hSignal->SetLineColor(plottingEngine.GetRootColorLine1());
        hSignal->GetXaxis()->SetTitle("time [ns]");
        hSignal->GetYaxis()->SetTitle("signal [fC / ns]");
        // --------------------------------- View the drift  ----------------------------------------------------
        // Create a viewer.
        TCanvas* cellCanvas = new TCanvas();
        ViewCell* viewC = new ViewCell();
        viewC->SetComponent(cmp);
        viewC->SetArea(-rTube,-rTube,0,rTube,rTube,1);
        viewC->SetCanvas(cellCanvas);
        cellCanvas->Update();
        
        ViewDrift* viewdrift = new ViewDrift();
        viewdrift->SetArea(-rTube, -rTube, 0., rTube, rTube, 2. );
        viewdrift->SetClusterMarkerSize(2);
        viewdrift->SetCollisionMarkerSize(5);
        viewdrift->SetCanvas(cellCanvas);
        
        
        ViewSignal* signalView = new ViewSignal();
        signalView->SetSensor(sensor);
        
        // --------------------------------- Heed Track ----------------------------------------------------
        // Track class
        const double momentum = 100.e+06; // eV/c
        TrackHeed* track = new TrackHeed();
        track->SetParticle("pi-");
        track->SetMomentum(momentum);
        track->SetSensor(sensor);
        track->EnableElectricField();
        track->EnablePlotting(viewdrift);
        track->EnableDeltaElectronTransport();
        
        // --------------------------------- Avalanche of electrons  ----------------------------------------------------
        //For simulating the electron avalanche we use the class AvalancheMicroscopic
        //AvalancheMC* aval = new AvalancheMC();
        AvalancheMC* aval = new AvalancheMC();
        
        // IONS
        AvalancheMC* ions = new AvalancheMC();
        ions->SetSensor(sensor);
        ions->SetDistanceSteps(0.001);
        ions->EnableSignalCalculation();
        ions->EnableInducedChargeCalculation();
        ions->EnablePlotting(viewdrift);

        // Electrons
        aval->SetSensor(sensor);
        // Switch on signal calculation.
        aval->EnableSignalCalculation();
//        aval->EnableInducedChargeCalculation();
        // Do the drift line calculation in time steps of 50 ps.
        ////aval->SetTimeSteps(0.1);
        aval->EnablePlotting(viewdrift);
        
        
        //    aval->EnableMagneticField();
        //    aval->SetIons();
        
        //    aval->SetSensor(sensor);
        //    aval->SetIntegrationAccuracy(1.e-9);
        //    aval->SetMaximumStepSize(0.0020);
        
        
        // --------------------------------- Simulating events  ----------------------------------------------------
        
        if(debug)
            track->EnableDebugging();
        TF1 * polya  = new TF1("polyaFun",polyaFun,0.,50000.,3);
        polya->SetParameters(1.9867,103.144,11485.6);
        
        vector<double> electronsTime, electronsPosition, electronsGain;
        for (int i = 0; i < nEvents; ++i) {
            hSignalElectrons[i] = new TH1F(Form("hSignalElectrons_%d",i), Form("hSignalElectrons_%d",i),800, 0., 3200);

            std::cout << "%%%%%%%%%%%%%%%%%        Event: " << i<<  "        %%%%%%%%%%%%%%%%%"<<  std::endl;
            viewdrift->Clear();
            sensor->ClearSignal();
            sensor->NewSignal();
            
            electronsTime.clear();
            electronsPosition.clear();
            electronsGain.clear();
            // Initial position and direction
            
            // Location of track
            double x0 = gRandom->Uniform(-rTube+0.05, -rWire-0.01);
            //double x0 = -0.01;
            double y0 = sqrt(rTube * rTube - x0 * x0);
            double z0 = 0.;
            double t0 = 0.;
            double totalTrackLength = 2*TMath::Abs(y0);
            
            bool trackBool = track->NewTrack(x0, y0, z0, tMin, 0., -1., 0.);
            if(trackBool){
                size_t idTrack;
                viewdrift->NewChargedParticleTrack(0., idTrack ,x0, y0, z0);
                // Loop Over clusters
                int nClusters=0;
                int nElectrons=0;
                double location=0;
                // Cluster
                double xc, yc, zc, tc, ec, extra;
                int nc=0;
                
                while (track->GetCluster(xc, yc, zc, tc, nc, ec, extra)) {
                    nClusters++;
                    nElectrons=nElectrons+nc;
                    hElectronsPerCluster->Fill(nc);
                    
                    viewdrift->AddIonisation(xc, yc, zc);
                    
                    // Find radial location of cluster
                    location = sqrt(xc * xc + yc * yc);
                    if(debug)
                        std::cout << "Location of Cluster: " << location <<", with "<<nc<<" electrons"<< std::endl;
                    
                    
                    // Now loop over electrons in cluster
                    // Electron start and endpoints, momentum direction and status
                    double xele, yele, zele, tele, eele, dxele, dyele, dzele;
                    xele=yele=zele=tele=eele=dxele=dyele=dzele=0;
                    if(location<=rTube){
                        for(int j = 0; j < nc; j++){
                            
                            track->GetElectron(j, xele, yele, zele, tele, eele, dxele, dyele, dzele);
                            // Simulate an avalanche for the current electron
                            const bool hole = false;
                            ////aval->DriftElectron(xele, yele, zele, tele);
//                            aval->AvalancheElectron(xele,yele,zele,tele,1,1);
                            aval->DriftElectron(xele,yele,zele,tele,1);

                            unsigned int ne, ni = 0;
                            aval->GetAvalancheSize(ne, ni);
                            hElectrons->Fill(ne);
                            
                            int EndpointsElectron = aval->GetNumberOfElectronEndpoints();
                            if(debug)
                                cout<<"     Electron:"<<j<<" with x: "<<xele<<", y: "<<yele<<" with endpoints: "<<EndpointsElectron<<endl;
                            for(int e=0;e<EndpointsElectron;e++){
                                double xele1, yele1, zele1, tele1, eele1;
                                double xele2, yele2, zele2, tele2, eele2;
                                int status;
                                xele1=yele1=zele1=tele1=xele2=yele2=zele2=tele2=status=eele1=eele2=0;
                                
                                aval->GetElectronEndpoint(e, xele1, yele1, zele1, tele1,
                                                          xele2, yele2, zele2, tele2,  status);
                                hSignalElectrons[i]->Fill(tele2-tele1);

                                if(driftIons){
                                    ions->DriftIon(xele1, yele1, zele1, tele1);
                                    int nEndpointsIons;
                                    nEndpointsIons = ions->GetNumberOfIonEndpoints();
                                    if(debug)
                                        cout<<"     Ion Endpoints: "<<nEndpointsIons<<endl;
                                    for (int k = nEndpointsIons; k--;) {
                                        int status_ion;
                                        double xi1, yi1, zi1, ti1, ei1;
                                        double xi2, yi2, zi2, ti2;
                                        ions->GetIonEndpoint(k, xi1, yi1, zi1, ti1, xi2, yi2, zi2, ti2, status_ion);
                                        hSignalElectrons[i]->Fill(ti2-ti1);
                                    }
                                }
                                double gainFactor = 0;
                                gainFactor = polya->GetRandom();
                                
                                if(TMath::Sqrt(xele1*xele1+yele1*yele2)<rTube && status==-5 && tele2-tele1>0){
                                    electronsTime.push_back(tele2-tele1);
                                    electronsPosition.push_back(TMath::Sqrt(xele1*xele1+yele1*yele2));
                                    electronsGain.push_back(gainFactor);
                                    rtRelationRawAll->Fill(TMath::Sqrt(xele1*xele1+yele1*yele2), tele2-tele1);
                                }
                                if(debug)
                                    cout<<"         Electron drift time: "<<tele2-tele1<<", with gain: "<<gainFactor<<endl;
                            }
                        }
                    }
                }
                
                hElectronsPerTrack->Fill(nElectrons/totalTrackLength);
                hClusters->Fill(nClusters/totalTrackLength);
                
                double minTime, minTimeElPosition;
                findMinimum(electronsTime,electronsPosition, minTime, minTimeElPosition);
                rtRelationRaw->Fill(minTimeElPosition,minTime);
                timeDistFirst->Fill(minTime);
                rtRelationRawPerp->Fill(TMath::Abs(x0),minTime);
                trRelationRawPerp->Fill(minTime,TMath::Abs(x0));
                double slope, amplitudeFirstPeak;
                double electronicsThreshold = 70000.;//7x10^4 electrons
                double timeAboveThr = vmmResponse(electronsTime,electronsGain,slope,electronicsThreshold,amplitudeFirstPeak);
                
                TF1 *calibFunction = new TF1("calibFunction","[0]*([1]/(x))+[2]-[3]*TMath::Log10(x)",0,400000);
                calibFunction->SetParameter(0,p0Calib);
                calibFunction->SetParameter(1,p1Calib);
                calibFunction->SetParameter(2,p2Calib);
                calibFunction->SetParameter(3,p3Calib);
                
                TF1 *getRfromT = new TF1("getRfromT","[0]+[1]*x+[2]*(x^2)+[3]*(x^3)",0,200);
                getRfromT->SetParameter(0,0.03898);
                getRfromT->SetParameter(1,0.004439);
                getRfromT->SetParameter(2,5.013e-06);
                getRfromT->SetParameter(3,-4.504e-08);

                posRes->Fill((getRfromT->Eval(timeAboveThr-(calibFunction->Eval(amplitudeFirstPeak))))-TMath::Abs(x0));
                posResVSR->Fill(TMath::Abs(x0),(getRfromT->Eval(TMath::Abs(timeAboveThr-(calibFunction->Eval(amplitudeFirstPeak))))-TMath::Abs(x0)));
                if(debug)
                    cout<<"Amp: "<<amplitudeFirstPeak<<", tCorrection: "<<calibFunction->Eval(amplitudeFirstPeak)<< endl;
                timeResThr->Fill(timeAboveThr-minTime);
                timeResThrCalib->Fill(timeAboveThr-(calibFunction->Eval(amplitudeFirstPeak))-minTime);

                if(debug)
                    cout<<"         Min time of electron: "<<minTime<<endl;
                
                
                if(PlottingBool){
                    signalView->PlotSignal("s");
                    cout<<"hit enter"<<endl;
                    getchar();
                }
            }// create tracks
            hSignalElectrons[i]->Write();
        }// event loop
        hElectrons->Write();
        
        if(histograming){
            
            
            TCanvas* ionCanvas = new TCanvas("ionCanvas","ionCanvas",800,800);
            ionCanvas->Divide(2,2);
            ionCanvas->cd(1);
            hElectronsPerCluster->GetXaxis()->SetTitle("number of electrons per cluster");
            hElectronsPerCluster->Draw();
            ionCanvas->cd(2);
            hClusters->GetXaxis()->SetTitle("number of cluster per cm");
            hClusters->Draw();
            ionCanvas->cd(3);
            hElectronsPerTrack->GetXaxis()->SetTitle("number of total electrons per cm");
            hElectronsPerTrack->Draw();
            ionCanvas->Update();
            
            TCanvas* rtCanvas = new TCanvas("rtCanvas","rtCanvas",800,400);
            rtCanvas->Divide(2,2);
            rtCanvas->cd(1);
            TF1 *ffit = new TF1("ffit",fitPol,0,rTube,2);
            ffit->SetLineColor(kRed);
            rtRelationRaw->Fit("ffit","R","",0,rTube);
            rtRelationRaw->Draw();
            rtCanvas->cd(2);
            rtRelationRawPerp->Fit("ffit","R","",0,rTube);
            rtRelationRawPerp->Draw();
            rtCanvas->cd(3);
            trRelationRawPerp->Fit("pol3","R","",0,0.7);
            trRelationRawPerp->Draw();
            rtCanvas->cd(4);
            rtRelationRawAll->Draw();
            rtCanvas->Update();
            
            
            TCanvas* resCanvas = new TCanvas("resCanvas","resCanvas",800,400);
            resCanvas->Divide(2,1);
            resCanvas->cd(1);
            posRes->Draw();
            resCanvas->cd(2);
            posResVSR->Draw();
            resCanvas->Update();
            
            TCanvas* tCanvas = new TCanvas("tCanvas","tCanvas",800,400);
            tCanvas->Divide(2,2);
            tCanvas->cd(1);
            timeDistFirst->Draw();
            tCanvas->cd(2);
            timeResThr->Fit("gaus");
            timeResThr->Draw();
            tCanvas->cd(3);
            timeResThrCalib->Fit("gaus");
            timeResThrCalib->Draw();
            tCanvas->Update();
            
            // --------------------------------- View CELL && geometry field --------------------------------------
            const bool plotSanity = false;
            if (plotSanity) {
                ViewGeometry* viewGeo = new ViewGeometry();
                viewGeo->SetGeometry(geo);
                viewGeo->Plot();
                
                
                
                // View of the Potential
                ViewField* fieldView = new ViewField();
                fieldView->SetComponent(cmp);
                fieldView->SetPlane(0., 0., 1., 0., 0., 0.);
                fieldView->SetArea(-0.2, 0. , 0.2, 0.);
                fieldView->AcknowledgeStatus(-700.);
                fieldView->SetVoltageRange(0., 3000.);
                fieldView->PlotProfile(0., 0., 0., 0., 0., 0.02);
                fieldView->PlotContour("e");
            }
        }
        cout<<"*********** END of Process **************"<<endl;
    }
    

    f->Close();
    
    app.Run(kTRUE);
    
}



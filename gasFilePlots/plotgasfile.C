#include <iostream>

#include "Garfield/MediumMagboltz.hh"
#include "Garfield/ViewMedium.hh"
#include "TApplication.h"
#include "TCanvas.h"
#include "TGaxis.h"
#include "TGraph.h"
#include "TH1.h"
#include "TLegend.h"
#include "TStyle.h"
using namespace Garfield;

int main(int argc, char* argv[]) {
    TApplication app("app", &argc, argv);

    MediumMagboltz gas;
    gas.LoadGasFile("he_90_ic4h10_10.gas");
    
    std::vector<double> efields;
    std::vector<double> bfields;
    std::vector<double> angles;
    gas.GetFieldGrid(efields, bfields, angles);
    const auto nE = efields.size();
    const auto nB = bfields.size();
    const auto nA = angles.size();
    std::vector<double> ve_v;
    std::vector<double> alpha_v;
    
    for (size_t j = 0; j < nB; ++j) {
        for (size_t k = 0; k < nA; ++k) {
            std::cout << "B = " << bfields[j]
            << " T, theta = " << angles[k] * RadToDegree << " degree\n";
            std::cout << "   E [V/cm]     vE [cm/us]    alpha [1/cm]\n";
            for (size_t i = 0; i < nE; ++i) {
                double ve = 0.;
                gas.GetElectronVelocityE(i, j, k, ve);
                // Convert from cm/ns to cm/us.
                ve *= 1.e3;
                ve_v.push_back(ve);
                double alpha = 0.;
                gas.GetElectronTownsend(i, j, k, alpha);
                alpha = exp(alpha);
                alpha_v.push_back(alpha);
                std::printf("%10.3f    %10.3f    %10.3f\n", efields[i], ve, alpha);
            }
        }
    }
    
    TGraph* gr_ve = new TGraph(nE, &efields[0], &alpha_v[0]);
    gr_ve->SetMarkerStyle(24);  // open circle
    gr_ve->SetMarkerColor(kOrange + 7);
    gr_ve->SetLineColor(kOrange + 7);
    gr_ve->SetLineStyle(7);
    TLegend* l2 = new TLegend(0.40, 0.15, 0.80, 0.30);
    l2->AddEntry(gr_ve, "He:iC_{4}H_{10} (90:10)", "PL");
    
    TCanvas* c2 = new TCanvas("c2", "c2", 800, 800);
    c2->SetLeftMargin(0.125);
    c2->SetLogy();
    c2->SetLogx();
    c2->cd();
    auto* h2 = c2->DrawFrame(90, 1e-1, 1.25e5, 1000);
    c2->Update();
    gr_ve->Draw("PC");
    h2->GetXaxis()->SetTitle("Electric Field (V/cm)");
    h2->GetYaxis()->SetTitle("Townsend coefficient a^2");
    l2->Draw();
    c2->Update();
    c2->SaveAs("Isobutane_ElectronVelocity.pdf");
    app.Run();

}

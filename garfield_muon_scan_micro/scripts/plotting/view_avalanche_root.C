#include <TFile.h>
#include <TObjArray.h>
#include <TPolyLine3D.h>
#include <TPolyMarker3D.h>
#include <TCanvas.h>
#include <TView.h>
#include <TStyle.h>
#include <TNamed.h>
#include <TParameter.h>
#include <TAxis3D.h>
#include <TROOT.h>
#include <TGLViewer.h>
#include <TSystem.h>

#include <iostream>
#include <string>

namespace {
template <typename T>
T* GetRequired(TFile& f, const char* name) {
  T* obj = dynamic_cast<T*>(f.Get(name));
  if (!obj) {
    std::cerr << "[ERROR] Missing object '" << name << "' in ROOT file.\n";
    return nullptr;
  }
  return obj;
}
}  // namespace

void view_avalanche_root(const char* filename,
                         bool drawWire = true,
                         bool drawEndpoints = true,
                         int maxTracks = -1,
                         int canvasW = 1400,
                         int canvasH = 1000) {
  TFile f(filename, "READ");
  if (f.IsZombie()) {
    std::cerr << "[ERROR] Could not open " << filename << "\n";
    return;
  }

  auto* tracks = GetRequired<TObjArray>(f, "tracks");
  if (!tracks) return;

  auto* wire = dynamic_cast<TObjArray*>(f.Get("wire_parts"));
  auto* starts = dynamic_cast<TObjArray*>(f.Get("start_markers"));
  auto* ends = dynamic_cast<TObjArray*>(f.Get("end_markers"));
  auto* title = dynamic_cast<TNamed*>(f.Get("title"));
  auto* input = dynamic_cast<TNamed*>(f.Get("input_jsonl"));
  auto* unit = dynamic_cast<TNamed*>(f.Get("unit_scale"));

  std::string canvasTitle = title ? title->GetTitle() : "Garfield ROOT Avalanche View";
  TCanvas* c = new TCanvas("c_avalanche_root", canvasTitle.c_str(), canvasW, canvasH);
  c->SetFillColor(0);
  c->SetGrid(0, 0);

  gStyle->SetCanvasPreferGL(true);

  bool first = true;
  const int nTracks = tracks->GetEntriesFast();
  const int nToDraw = (maxTracks > 0 && maxTracks < nTracks) ? maxTracks : nTracks;

  if (drawWire && wire) {
    for (int i = 0; i < wire->GetEntriesFast(); ++i) {
      TObject* obj = wire->At(i);
      auto* line = dynamic_cast<TPolyLine3D*>(obj);
      if (!line) continue;
      if (first) {
        line->Draw();
        first = false;
      } else {
        line->Draw("same");
      }
    }
  }

  for (int i = 0; i < nToDraw; ++i) {
    auto* line = dynamic_cast<TPolyLine3D*>(tracks->At(i));
    if (!line) continue;
    if (first) {
      line->Draw();
      first = false;
    } else {
      line->Draw("same");
    }
  }

  if (drawEndpoints && starts && ends) {
    const int nStart = starts->GetEntriesFast();
    const int nEnd = ends->GetEntriesFast();
    const int nMark = (maxTracks > 0) ? std::min(maxTracks, std::min(nStart, nEnd)) : std::min(nStart, nEnd);
    for (int i = 0; i < nMark; ++i) {
      auto* s = dynamic_cast<TPolyMarker3D*>(starts->At(i));
      auto* e = dynamic_cast<TPolyMarker3D*>(ends->At(i));
      if (s) s->Draw("same");
      if (e) e->Draw("same");
    }
  }

  c->Modified();
  c->Update();

  if (gPad) {
    TView* view = gPad->GetView();
    if (view) {
      view->ShowAxis();
    }
  }

  if (unit) {
    std::cout << "[INFO] Stored coordinate unit scale: " << unit->GetTitle() << "\n";
  }
  if (input) {
    std::cout << "[INFO] Source JSONL: " << input->GetTitle() << "\n";
  }
  std::cout << "[INFO] Drawn tracks: " << nToDraw << " / " << nTracks << "\n";
  std::cout << "[INFO] Interactive controls: left-drag rotate, wheel zoom, middle/right drag pan (backend dependent).\n";
  std::cout << "[INFO] Keep this ROOT session open to interact with the 3D viewer.\n";

  if (gPad) {
    auto* glv = (TGLViewer*)gPad->GetViewer3D("ogl");
    if (glv) {
      glv->SetCurrentCamera(TGLViewer::kCameraPerspXOY);
      glv->RefreshPadEditor(glv);
    }
  }
}

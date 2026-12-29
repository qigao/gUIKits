#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace gUIkits::interaction {

// A parallelogram in document units. u and v are the full edge vectors from
// the local upper left, so the axes may be mirrored or skewed. The host
// supplies a non-singular frame for resizing and the viewport scale for grips.
struct TransformFrame {
  struct Point {
    double x, y;
    Point operator+(Point p) const { return {x+p.x, y+p.y}; }
    Point operator-(Point p) const { return {x-p.x, y-p.y}; }
    Point operator*(double k) const { return {x*k, y*k}; }
    double length() const { return std::hypot(x,y); }
    double cross(Point p) const { return x*p.y-y*p.x; }
  };
  struct Matrix { double a,b,c,d,e,f; };
  enum Handle { Left=1, Top=2, Right=4, Bottom=8, Rotate=16 };
  static constexpr int sides[]={Left|Top, Right|Top, Right|Bottom, Left|Bottom,
                                Left, Top, Right, Bottom};
  Point origin, u, v;
  Point at(double x, double y) const { return origin+u*x+v*y; }
  Point center() const { return at(.5,.5); }
  double width() const { return u.length(); }
  double height() const { return v.length(); }

  static constexpr double radians=3.14159265358979323846/180;
  static double normalize(double degrees) {
    double a=std::remainder(degrees,360.);
    return a==180 ? -180 : a;
  }
  double angle() const { return normalize(std::atan2(u.y,u.x)/radians); }
  TransformFrame rotated(double degrees) const {
    const double c=std::cos(degrees*radians), s=std::sin(degrees*radians);
    const auto turn=[&](Point p) { return Point{c*p.x-s*p.y, s*p.x+c*p.y}; };
    Point x=turn(u), y=turn(v);
    return {center()-(x+y)*.5,x,y};
  }
  TransformFrame turn(Point start, Point current, double snap=0) const {
    Point a=start-center(), b=current-center();
    if (b.x==0 && b.y==0) return *this;
    double delta=std::atan2(a.cross(b),a.x*b.x+a.y*b.y)/radians;
    if (snap>0) delta=std::round((angle()+delta)/snap)*snap-angle();
    return rotated(delta);
  }

  // Drag deltas are measured from pointer-down, including when the user
  // pressed off-center in the hit area. Keep the opposite edge or corner fixed.
  TransformFrame resized(int side, Point delta, bool lock, bool centered, double minimum) const {
    const double det=u.cross(v), w=width(), h=height();
    const int x=side&Left ? -1 : side&Right ? 1 : 0;
    const int y=side&Top ? -1 : side&Bottom ? 1 : 0;
    double sx=1+x*delta.cross(v)/det*(centered ? 2 : 1);
    double sy=1+y*u.cross(delta)/det*(centered ? 2 : 1);
    const double minX=std::min(1.,minimum/w), minY=std::min(1.,minimum/h);
    if (lock) {
      const double factor=x && y ? (sx*w*w+sy*h*h)/(w*w+h*h) : x ? sx : sy;
      sx=sy=std::max({factor,minX,minY});
    } else {
      sx=std::max(minX,sx);
      sy=std::max(minY,sy);
    }
    const double ax=centered ? .5 : (1-x)*.5, ay=centered ? .5 : (1-y)*.5;
    return {at(ax*(1-sx),ay*(1-sy)),u*sx,v*sy};
  }

  // Map the starting frame to the preview in document coordinates.
  Matrix mapping_to(const TransformFrame& dest) const {
    const double det=u.cross(v);
    Point x=(dest.u*v.y-dest.v*u.y)*(1/det);
    Point y=(dest.v*u.x-dest.u*v.x)*(1/det);
    Point t=dest.origin-x*origin.x-y*origin.y;
    return {x.x,x.y,y.x,y.y,t.x,t.y};
  }

  std::optional<Point> grip(int side, double scale) const {
    const double w=width()*scale, h=height()*scale;
    if (((side==Top || side==Bottom) && w<24) ||
        ((side==Left || side==Right) && h<24)) return {};
    const double x=side&Left ? -1 : side&Right ? 1 : 0;
    const double y=side&Top ? -1 : side&Bottom ? 1 : 0;
    return center()+u*(x*std::max(.5,8/w))+v*(y*std::max(.5,8/h));
  }
  Point rotation_grip(double scale, bool below=false) const {
    const auto base=*grip(below ? Bottom|Left : Top|Left,scale);
    const auto end=*grip(below ? Bottom|Right : Top|Right,scale);
    Point normal{u.y,-u.x};
    double sign=(u.cross(v)<0) != below ? -1 : 1;
    return (base+end)*.5+normal*(sign*28/(width()*scale));
  }
  int hit(Point p, double scale, std::optional<Point> rotation) const {
    if (rotation && (p-*rotation).length()*scale<=12) return Rotate;
    // Keep a move target at the center of small objects and split overlaps
    // at the midpoint between neighboring handles.
    double nearest=std::min(12.,(p-center()).length()*scale);
    int result=0;
    for (int side:sides) {
      auto q=grip(side,scale);
      if (!q) continue;
      double d=(p-*q).length()*scale;
      if (d<nearest) { result=side; nearest=d; }
    }
    return result;
  }
};
} // namespace gUIkits::interaction

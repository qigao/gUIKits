#include <gUIkits/interaction/bottom_sheet.h>
#include <gUIkits/interaction/list_drag.h>
#include <gUIkits/interaction/navigation.h>
#include <gUIkits/interaction/pan_zoom.h>
#include <gUIkits/interaction/refresh_scroll.h>
#include <gUIkits/interaction/snap_sheet.h>
#include <gUIkits/interaction/swipe_progress.h>
#include <gUIkits/interaction/swipe_reveal.h>
#include <gUIkits/interaction/transform_frame.h>


#include <limits>
#include <tinytest.hpp>

spec("TransformFrame") {
  using Frame=gUIkits::interaction::TransformFrame;
  it("turns around the center and stretches along the turned width") {
    Frame original{{216,159},{288,0},{0,162}};
    const auto a=original.turn({360,140},{410,153},15);
    check(std::abs(a.angle()-30)<1e-9);
    check(std::abs(a.origin.x-275.79234)<.00001);
    check(std::abs(a.origin.y-97.85194)<.00001);
    auto b=a.resized(Frame::Right,a.u*.125,false,false,1);
    check(std::abs(b.width()-324)<1e-9);
    check(std::abs(b.height()-162)<1e-9);
    check((a.origin-b.origin).length()<1e-9);
    check((a.at(0,1)-b.at(0,1)).length()<1e-9);
    const auto m=a.mapping_to(b);
    auto q=a.at(1,1);
    check(std::abs(m.a*q.x+m.c*q.y+m.e-b.at(1,1).x)<1e-9);
    check(std::abs(m.b*q.x+m.d*q.y+m.f-b.at(1,1).y)<1e-9);
  }
  it("preserves mirror and skew in a centered proportional resize") {
    Frame a{{50,60},{-32,24},{20,16}};
    auto b=a.resized(Frame::Left,a.u*(-.25),true,true,1);
    check((a.center()-b.center()).length()<1e-9);
    check((b.u-a.u*1.5).length()<1e-9);
    check((b.v-a.v*1.5).length()<1e-9);
    check(b.u.cross(b.v)<0);
  }
  it("snaps the final angle when crossing the negative X axis") {
    Frame a{{-50,-20},{100,0},{0,40}};
    auto b=a.rotated(169);
    auto turned=b.turn({50,0},{40,17},15);
    check(std::abs(turned.angle()+165)<1e-9);
    check(turned.center().length()<1e-9);
    check(std::abs(turned.width()-100)<1e-9);
  }
  it("keeps the opposite corner when a drag crosses the anchor") {
    Frame a{{20,40},{80,0},{0,100}};
    auto b=a.resized(Frame::Top|Frame::Left,{320,400},false,false,1);
    check(std::abs(b.width()-1)<1e-9);
    check(std::abs(b.height()-1)<1e-9);
    check((b.at(1,1)-a.at(1,1)).length()<1e-9);
  }
  it("hits grips in screen units and leaves the middle available") {
    Frame a{{10,10},{6,0},{0,6}};
    check_equal(a.hit(a.center(),1,a.rotation_grip(1)),0);
    check_false(a.grip(Frame::Top,1).has_value());
    auto b=a.rotated(45);
    const auto r=b.rotation_grip(6);
    check(std::abs((r-b.at(.5,0)).length()*6-28)<1e-9);
    check_equal(b.hit(r,6,r),int(Frame::Rotate));
    check_equal(b.hit(b.at(1,.5),6,r),int(Frame::Right));
  }
}

spec("ListDrag") {
  it("distinguishes taps from scrolling even at the list limits") {
    gUIkits::interaction::ListDrag drag;
    float offset = 0;
    drag.begin(2, 60, offset);
    check_false(drag.move(58, 100, offset));
    check(drag.release(2, 59, 100, offset));
    check_false(drag.active());
    drag.begin(2, 60, offset);
    check_false(drag.release(3, 59, 100, offset));
    drag.begin(2, 60, offset);
    check(drag.move(80, 100, offset));
    check(offset == 0);
    check_false(drag.release(2, 60, 100, offset));
    drag.begin(2, 60, offset);
    check_false(drag.release(2, -100, 100, offset));
    check(offset == 100);
    drag.begin(2, 60, offset);
    check_false(drag.move(std::numeric_limits<float>::quiet_NaN(), 100, offset));
    check(!drag.active() && offset == 100);
  }
}

spec("NavigationStack") {
  it("keeps a root and commits a preview exactly once") {
    gUIkits::interaction::NavigationStack<int> pages(1);
    check_false(pages.pop());
    check_false(pages.begin_back());
    pages.push(2);
    pages.push(3);
    pages.replace(4);
    check(pages.size() == 3 && *pages.previous() == 2);
    check(pages.begin_back());
    pages.update_back(2);
    pages.update_back(std::numeric_limits<float>::quiet_NaN());
    check(pages.progress() == 1 && pages.current() == 4);
    pages.update_back(.4f);
    check_false(pages.needs_frame());
    check(pages.release_back(false));
    check_false(pages.advance(.016));
    check(pages.progress() < .4f && pages.progress() > 0);
    check(pages.begin_back());
    check(pages.release_back(true));
    check_false(pages.release_back(true));
    int pops = 0;
    for (int i = 0; i < 120; ++i) pops += pages.advance(1.0 / 120);
    check(pops == 1 && pages.current() == 2 && !pages.busy());
    check(pages.begin_back());
    pages.update_back(-1);
    check(pages.progress() == 0);
    pages.push(5);
    check_false(pages.release_back(true));
    check(pages.current() == 5 && !pages.busy());
    check(pages.begin_back() && pages.release_back(true) && pages.advance(0, true));
    check(pages.pop() && pages.current() == 1 && !pages.previous());
  }
}

spec("SwipeProgress") {
  it("honors an external gesture decision regardless of distance") {
    using namespace gUIkits::interaction;
    SwipeProgress swipe;
    check(swipe.begin(0, 1, 0));
    swipe.move(.95f, 16);
    swipe.settle(false, {});
    swipe.settle(true, {}); // Duplicate finish cannot change the decision.
    check_false(swipe.advance(16, true));
    check(swipe.progress() == 0);
    check(swipe.begin(0, 1, 32));
    swipe.move(.01f, 48);
    swipe.settle(true, {});
    check(swipe.advance(16, true));
    check_false(swipe.advance(16, true));
    check(swipe.progress() == 1);
  }

  it("lets a new drag catch a returning spring and commits a fling once") {
    using namespace gUIkits::interaction;
    SwipeProgress swipe;
    check_false(swipe.begin(20, 0, 0));
    check(swipe.begin(20, 400, 0));
    swipe.move(300, 40);
    swipe.move(150, 80);
    swipe.release(80, false, {});
    check_false(swipe.committing());
    check_false(swipe.advance(16, false));
    const auto midway = swipe.progress();
    check(midway > 0 && midway < .325f);
    check(swipe.begin(50, 400, 120));
    check(swipe.progress() == midway);
    swipe.move(390, 140);
    swipe.release(141, true, {});
    check_false(swipe.advance(16, true));
    check(swipe.progress() == 0);
    check(swipe.begin(80, 400, 200));
    swipe.move(171, 232);
    swipe.release(234, false, {});
    check(swipe.committing());
    check_false(swipe.begin(80, 400, 240));
    int commits = 0;
    for (int i = 0; i < 100; ++i) commits += int(swipe.advance(16, false));
    check(commits == 1 && swipe.progress() == 1 && !swipe.settling());
    swipe.reset();
    check(swipe.begin(80, 400, 300));
    swipe.move(171, 332);
    swipe.release(480, false, {});
    check_false(swipe.committing());
  }
}

spec("Refreshable scrolling") {
  it("arms only a pull that began at the top and issues one request on release") {
    gUIkits::interaction::RefreshScroll list;
    list.resize(750, 500, 58);
    list.jump(25);
    list.begin(120, 0);
    list.move(350, 20);
    check(!list.armed());
    check(!list.release(30));
    list.begin(80, 50);
    list.move(205, 65);
    check(list.armed());
    list.move(120, 80);
    check(!list.armed());
    list.move(240, 90);
    check(list.release(100));
    check(!list.release(100));
    check(list.advance(16, false));
    check(list.pull() > 0);
    list.advance(16, true);
    check(!list.advance(16, false));
  }

  it("clamps inertia, restores cancelled offsets and keeps short headers collapsible") {
    gUIkits::interaction::RefreshScroll list;
    list.resize(850, 500, 60);
    list.begin(200, 0);
    list.move(130, 16);
    list.move(130, 20);
    check(!list.release(20));
    check(list.advance(16, false));
    check(list.offset() > 70);
    list.advance(1000, false);
    check_equal(list.offset(), 350.f);
    check(!list.advance(16, false));
    list.resize(300, 500, 60);
    check_equal(list.offset(), 60.f);
    list.begin(10, 30);
    list.move(120, 46);
    check(!list.release(60, true));
    check_equal(list.collapse(), 1.f);
  }
}

spec("Mobile gesture state") {
  it("keeps the magnified point under the fingers and limits panning to the content") {
    gUIkits::interaction::PanZoom view;
    const gUIkits::interaction::PanZoom::Layout layout{200, 100, 200, 100};
    view.magnify(layout, 3, 50, 75, 2);
    const auto bounds = view.bounds(layout);
    check(bounds.project_x(.25f) == 50 && bounds.project_y(.75f) == 75);
    view.magnify(layout, 3, 50, 75, 1, 500, -500);
    check(view.panX == 100 && view.panY == -50);
    view.magnify(layout, 3, 50, 75, .1f);
    check(view.zoom == 1 && view.panX == 0 && view.panY == 0);
  }

  it("restores an open row on cancellation without a second reveal event") {
    gUIkits::interaction::SwipeReveal row(80);
    row.begin();
    row.drag(-55);
    check(row.release(false));
    check(row.advance(16, true) && row.offset() == 80);
    row.begin();
    row.drag(75);
    check(!row.release(true));
    check(row.advance(16, true) && row.open() && row.offset() == 80);
    row.close();
    check(row.advance(16, true) && row.offset() == 0 && !row.settling());
  }

  it("restores an open sheet on cancelled drag and stops once hidden") {
    gUIkits::interaction::BottomSheet sheet;
    sheet.present();
    check(sheet.advance(16, true) && sheet.progress() == 1);
    check(sheet.begin_drag(50, 400, 0));
    sheet.drag(350, 20);
    check(sheet.progress() == .25f);
    sheet.release(24, true);
    check(sheet.advance(16, true) && sheet.progress() == 1);
    sheet.dismiss();
    check(sheet.advance(16, true) && !sheet.visible() && !sheet.needs_frame());
  }

  it("scrolls past the top stop only for a content drag") {
    gUIkits::interaction::SnapSheet sheet;
    sheet.resize(100, 300, 500, 800);
    sheet.begin(400, 0, true);
    sheet.move(100, 16);
    check(sheet.height() == 500 && sheet.scroll() == 0);
    sheet.end(32);
    sheet.begin(400, 50, false);
    sheet.move(280, 66);
    sheet.end(80);
    check(sheet.target() == 2 && sheet.height() == 500 && sheet.scroll() == 120);
    sheet.snap(1);
    check(sheet.advance(16, true) && sheet.height() == 300 && sheet.scroll() == 0);
    check(!sheet.advance(16, false));
  }
}

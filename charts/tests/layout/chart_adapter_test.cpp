#include "dotgraph_layout.h"
#include "flowchart_layout.h"
#include "glayout/polyline.h"
#include "glayout/polyline_nudging.h"
#include "glayout/nudging.h"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
void check(bool value, const char* description) {
    if (!value) throw std::runtime_error(description);
}

bool different(double a, double b) { return std::abs(a-b) > 1e-8; }
}

int main() {
    try {
        {
            char aid[]="A", bid[]="B", cid[]="C", dangling[]="unknown";
            DotGraphNode a{}, b{}, c{};
            a.id=aid; b.id=bid; c.id=cid;
            DotGraphEdge ab{}, bc{};
            ab.from=aid; ab.to=bid; ab.next=&bc;
            bc.from=bid; bc.to=cid;
            DotGraphDiagram diagram{};
            diagram.nodes=&a; diagram.edges=&ab; diagram.rankdir=DG_RANKDIR_TB;
            const std::vector<DotGraphNode*> nodes{&a,&b,&c};
            const std::unordered_map<std::string,std::size_t> index{{"A",0},{"B",1},{"C",2}};
            const std::vector<double> widths{20,50,30}, heights{25,15,35};
            auto tb=dotgraph::place_dot_nodes(&diagram,nodes,index,widths,heights,16,20);
            check(tb.nodes.size()==3 && tb.nodes[0].y<tb.nodes[1].y &&
                  tb.nodes[1].y<tb.nodes[2].y,"DOT top-to-bottom rank");
#if __has_include(<glayout/compound.h>)
            DotGraphNodeRef ref{};
            ref.id=aid;
            DotGraphSubGraph outer{}, inner{};
            outer.is_cluster=inner.is_cluster=1;
            outer.children=&inner;
            outer.node_refs=inner.node_refs=&ref;
            diagram.subgraphs=&outer;
            auto nested=dotgraph::place_dot_nodes(&diagram,nodes,index,widths,heights,16,20);
            check(nested.nodes[0].y >= 72-1e-7 && nested.nodes[0].x >= 40-1e-7,
                  "DOT nested clusters retain both header and side paddings");
            diagram.subgraphs=nullptr;
#endif
            diagram.rankdir=DG_RANKDIR_RL;
            auto rl=dotgraph::place_dot_nodes(&diagram,nodes,index,widths,heights,16,20);
            check(rl.nodes[0].x>rl.nodes[1].x && rl.nodes[1].x>rl.nodes[2].x,
                  "DOT right-to-left rank");
            check(rl.nodes[1].width==widths[1] && different(tb.nodes[1].y,rl.nodes[1].y),
                  "DOT stable index and shape dimensions");
            bc.to=dangling;
            bool rejected=false;
            try { (void)dotgraph::place_dot_nodes(&diagram,nodes,index,widths,heights,16,20); }
            catch(const std::invalid_argument&) {rejected=true;}
            check(rejected,"DOT dangling endpoint rejected");
        }
        {
            char aid[]="Start", bid[]="End", direction[]="TB", bad[]="Sideways";
            FlowchartNode a{},b{};
            a.id=aid; b.id=bid;
            FlowchartEdge ab{}; ab.from=aid; ab.to=bid;
            FlowchartDiagram diagram{};
            diagram.nodes=&a; diagram.edges=&ab; diagram.direction=direction;
            const std::vector<FlowchartNode*> nodes{&a,&b};
            const std::unordered_map<std::string,std::size_t> index{{"Start",0},{"End",1}};
            const std::vector<double> widths{24,48}, heights{18,30};
            auto tb=mermaid::flowchart::place_flowchart_nodes(&diagram,nodes,index,widths,heights,18,44);
            check(tb.nodes.size()==2 && tb.nodes[0].y<tb.nodes[1].y,"Mermaid top-to-bottom rank");
#if __has_include(<glayout/compound.h>)
            FlowchartNodeRef ref{};
            ref.id=aid;
            FlowchartSubGraph outer{}, inner{};
            outer.children=&inner;
            inner.node_refs=&ref;
            diagram.subgraphs=&outer;
            auto nested=mermaid::flowchart::place_flowchart_nodes(
                &diagram,nodes,index,widths,heights,18,44);
            check(nested.nodes[0].y >= 72-1e-7 && nested.nodes[0].x >= 40-1e-7,
                  "Mermaid nested subgraphs retain both header and side paddings");
            diagram.subgraphs=nullptr;
#endif
            char left_to_right[]="LR";
            diagram.direction=left_to_right;
            auto lr=mermaid::flowchart::place_flowchart_nodes(&diagram,nodes,index,widths,heights,18,44);
            check(lr.nodes[0].x<lr.nodes[1].x,"Mermaid left-to-right rank");
            diagram.direction=bad;
            bool rejected=false;
            try { (void)mermaid::flowchart::place_flowchart_nodes(&diagram,nodes,index,widths,heights,18,44); }
            catch(const std::invalid_argument&) {rejected=true;}
            check(rejected,"Mermaid unsupported direction rejected");
        }
        {
            char aid[]="First",bid[]="Second", label[]="first";
            DotGraphNode a{}, b{}; a.id=aid; b.id=bid; a.next=&b;
            DotGraphEdge edge{}; edge.from=aid; edge.to=bid;
            DotGraphDiagram diagram{};
            diagram.nodes=&a; diagram.edges=&edge; diagram.rankdir=DG_RANKDIR_TB;
            // Upstream parser sets these to -1 when unspecified.
            diagram.routing_shape_buffer=-1;
            diagram.routing_nudging_distance=-1;
            diagram.routing_segment_penalty=-1;
            diagram.routing_angle_penalty=-1;
            diagram.routing_crossing_penalty=-1;
            diagram.routing_nudge_orthogonal_ends=-1;
            diagram.routing_nudge_shared_paths=-1;
            std::unordered_map<std::string,std::size_t> lookup{{"First",0},{"Second",1}};
            glayout::Layout layout;
            layout.nodes={{0,0,30,30},{140,80,30,30}};
            diagram.routing_mode=DG_ROUTE_POLYLINE;
            auto poly=dotgraph::route_dot_edges(&diagram,lookup,layout);
            check(poly.edges.size()==1 && poly.edges.front().points.size()>=4,
                  "DOT Polyline adapter returns native anchors and stubs");
            glayout::PolylineOptions polyopt;
            check(static_cast<bool>(glayout::validate_polyline_routes(
                layout,{{{0,glayout::Side::South},{1,glayout::Side::North}}},poly,polyopt)),
                "DOT native polyline geometry validated");
            diagram.routing_mode=DG_ROUTE_ORTHOGONAL;
            auto ortho=dotgraph::route_dot_edges(&diagram,lookup,layout);
            check(ortho.edges.size()==1,"DOT native orthogonal still callable");
            diagram.routing_mode=DG_ROUTE_POLYLINE;
            diagram.routing_nudging_distance=4;
            auto single=dotgraph::route_dot_edges(&diagram,lookup,layout);
            check(single.edges.size()==1,"DOT single-edge nudging leaves a valid route");
            diagram.routing_nudging_distance=-1;
            DotGraphEdge duplicate{};
            duplicate.from=aid; duplicate.to=bid; edge.next=&duplicate;
            diagram.rankdir=DG_RANKDIR_LR;
            layout.nodes={{0,0,30,30},{170,0,30,30}};
            diagram.routing_mode=DG_ROUTE_ORTHOGONAL;
            diagram.routing_nudging_distance=12;
            auto nudged=dotgraph::route_dot_edges(&diagram,lookup,layout);
            check(nudged.edges.size()==2,"DOT paired nudging routes emitted");
            glayout::RouteInteractions dot_audit;
            glayout::NudgingOptions dot_options;
            check(static_cast<bool>(glayout::audit_orthogonal_interactions(
                layout,{{{0,glayout::Side::East},{1,glayout::Side::West}},
                        {{0,glayout::Side::East},{1,glayout::Side::West}}},
                nudged,dot_audit,dot_options)),"DOT nudging geometry audited");
            check(dot_audit.shared_length<140,"DOT native nudging reduces duplicate overlap");
            // The independent Polyline nudger also separates duplicate routes.
            diagram.routing_mode=DG_ROUTE_POLYLINE;
            auto nudged_poly=dotgraph::route_dot_edges(&diagram,lookup,layout);
            glayout::PolylineInteractions poly_audit;
            check(static_cast<bool>(glayout::audit_polyline_interactions(
                layout,{{{0,glayout::Side::East},{1,glayout::Side::West}},
                        {{0,glayout::Side::East},{1,glayout::Side::West}}},
                nudged_poly,poly_audit)),"DOT polyline nudging independently audited");
            check(poly_audit.shared_length<140,"DOT native Polyline reduces duplicate overlap");
            diagram.routing_nudging_distance=-1;
            edge.next=nullptr;
            edge.from_port=label;
            char entry[]="entry";
            edge.to_port=entry;
            const std::vector<dotgraph::MeasuredDotPort> measured{
                {"First", "first", DG_COMPASS_E, 30.0, 7.5},
                {"Second", "entry", DG_COMPASS_W, 0.0, 22.5}
            };
            auto named=dotgraph::route_dot_edges(&diagram,lookup,layout,measured);
            check(named.edges.size()==1,"DOT named-port Polyline route emitted");
            check(named.edges[0].points.front().x==30.0 &&
                  named.edges[0].points.front().y==7.5 &&
                  named.edges[0].points.back().x==170.0 &&
                  named.edges[0].points.back().y==22.5,
                  "named DOT endpoints keep actual measured anchors");
            auto actual_requests=std::vector<glayout::RouteRequest>{
                {{0,glayout::Side::East,0.25},
                 {1,glayout::Side::West,0.75}}};
            check(static_cast<bool>(glayout::validate_polyline_routes(
                layout,actual_requests,named)),"named Polyline routes independently validated");
            diagram.routing_mode=DG_ROUTE_ORTHOGONAL;
            auto named_ortho=dotgraph::route_dot_edges(&diagram,lookup,layout,measured);
            check(static_cast<bool>(glayout::validate_orthogonal_routes(
                layout,actual_requests,named_ortho)),"named Orthogonal paths validated");
            edge.from_compass=DG_COMPASS_S;
            bool rejected=false;
            try { (void)dotgraph::route_dot_edges(&diagram,lookup,layout,measured); }
            catch(const std::invalid_argument&) { rejected=true; }
            check(rejected,"incompatible compass cannot move a measured named anchor");
            edge.from_compass=DG_COMPASS_NONE;
            rejected=false;
            try { (void)dotgraph::route_dot_edges(&diagram,lookup,layout); }
            catch(const std::invalid_argument&) { rejected=true; }
            check(rejected,"DOT named ports with no supplied measurements reject explicitly");
            auto invalid_measurement=measured;
            invalid_measurement[0].local_x=5.0;
            rejected=false;
            try { (void)dotgraph::route_dot_edges(&diagram,lookup,layout,invalid_measurement); }
            catch(const std::invalid_argument&) { rejected=true; }
            check(rejected,"interior named port geometry rejects without snapping");
        }
        {
            char aid[]="Top",bid[]="Bottom",direction[]="TB";
            FlowchartNode a{},b{}; a.id=aid; b.id=bid; a.next=&b;
            FlowchartEdge edge{}; edge.from=aid; edge.to=bid;
            FlowchartDiagram diagram{};
            diagram.nodes=&a; diagram.edges=&edge; diagram.direction=direction;
            diagram.routing_shape_buffer=-1;
            diagram.routing_nudging_distance=-1;
            diagram.routing_segment_penalty=-1;
            diagram.routing_angle_penalty=-1;
            diagram.routing_crossing_penalty=-1;
            diagram.routing_nudge_orthogonal_ends=-1;
            diagram.routing_nudge_shared_paths=-1;
            std::unordered_map<std::string,std::size_t> lookup{{"Top",0},{"Bottom",1}};
            glayout::Layout layout;
            layout.nodes={{0,0,30,30},{110,130,30,30}};
            diagram.routing_mode=FC_ROUTE_POLYLINE;
            auto poly=mermaid::flowchart::route_flowchart_edges(&diagram,lookup,layout);
            check(poly.edges.size()==1 && poly.edges[0].points.size()>=4,
                  "Mermaid Polyline separate solver selected");
            check(static_cast<bool>(glayout::validate_polyline_routes(
                layout,{{{0},{1}}},poly)),"Mermaid Polyline geometry validated");
            diagram.routing_mode=FC_ROUTE_ORTHOGONAL;
            auto ortho=mermaid::flowchart::route_flowchart_edges(&diagram,lookup,layout);
            check(ortho.edges.size()==1,"Mermaid orthogonal mode independent");
            diagram.routing_mode=FC_ROUTE_POLYLINE;
            diagram.routing_segment_penalty=2;
            bool rejected=false;
            try { (void)mermaid::flowchart::route_flowchart_edges(&diagram,lookup,layout); }
            catch(const std::invalid_argument&) { rejected=true; }
            check(rejected,"Mermaid polyline unsupported bend penalty rejected");
            diagram.routing_segment_penalty=-1;
            FlowchartEdge duplicate{}; duplicate.from=aid; duplicate.to=bid;
            edge.next=&duplicate;
            layout.nodes={{0,0,30,30},{170,0,30,30}};
            diagram.routing_mode=FC_ROUTE_ORTHOGONAL;
            diagram.routing_nudging_distance=12;
            auto nudged=mermaid::flowchart::route_flowchart_edges(&diagram,lookup,layout);
            check(nudged.edges.size()==2,"Mermaid paired nudging routes emitted");
            glayout::NudgingOptions joint;
            glayout::RouteInteractions mermaid_audit;
            check(static_cast<bool>(glayout::audit_orthogonal_interactions(
                layout,{{{0},{1}},{{0},{1}}},nudged,mermaid_audit,joint)),
                "Mermaid nudging geometry audited");
            check(mermaid_audit.shared_length<140,"Mermaid native nudging reduces shared overlap");
            diagram.routing_mode=FC_ROUTE_POLYLINE;
            auto nudged_poly=mermaid::flowchart::route_flowchart_edges(&diagram,lookup,layout);
            glayout::PolylineInteractions poly_audit;
            check(static_cast<bool>(glayout::audit_polyline_interactions(
                layout,{{{0},{1}},{{0},{1}}},nudged_poly,poly_audit)),
                "Mermaid native Polyline nudging geometry audited");
            check(poly_audit.shared_length<140,
                "Mermaid native Polyline nudging reduces shared segment length");
        }
        std::cout<<"chart adapters: all checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "chart adapters: " << e.what() << '\n';
        return 1;
    }
}

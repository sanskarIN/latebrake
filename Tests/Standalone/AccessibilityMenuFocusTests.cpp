#include "Accessibility/MenuFocusGraph.h"
#include "AccessibilityPresentationTestSupport.h"
#include <iostream>

int main()
{
    using namespace latebrake::accessibility;
    using namespace latebrake::accessibility::test;
    MenuFocusGraph graph;
    Require(graph.Add({1,0,2,0,0,true,true}),"add one");
    Require(graph.Add({2,1,3,0,0,true,true}),"add two");
    Require(graph.Add({3,2,0,0,0,true,true}),"add three");
    Require(graph.Validate().valid,"valid graph");
    Require(graph.Move(1,FocusDirection::Down)==2,"move direct");
    graph.SetEnabled(2,false);
    Require(graph.Move(1,FocusDirection::Down)==3,"skip disabled");
    FocusMemory memory;
    Require(memory.Remember(10,3),"remember");
    Require(memory.Restore(10,graph)==3,"restore visible");
    graph.SetVisible(3,false);
    Require(memory.Restore(10,graph)==1,"fallback first");
    MenuFocusGraph broken;
    Require(broken.Add({4,0,99,0,0,true,true}),"add broken");
    const auto report=broken.Validate();
    Require(!report.valid && report.missingTarget,"missing target");
    std::cout << "Accessibility menu focus tests passed.\n";
}

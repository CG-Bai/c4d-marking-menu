#include "../plugins/c4d_marking_menu/source/gesture_math.h"
#include "../plugins/c4d_marking_menu/source/menu_layout.h"
#include "../plugins/c4d_marking_menu/source/submenu_layout.h"
#include "../plugins/c4d_marking_menu/source/command_names_generated.h"
#include "../plugins/c4d_marking_menu/source/native_menu_presets_generated.h"
#include "../plugins/c4d_marking_menu/source/configuration_logic.h"
#include "../plugins/c4d_marking_menu/source/screen_layout.h"
#include "../plugins/c4d_marking_menu/source/overlay_pixels.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

int main()
{
    int failures = 0;
    const auto check = [&](bool ok, const char* name) {
        if (!ok) { std::printf("FAIL: %s\n", name); ++failures; }
    };
    const double x[] = {0, 100, 100, 100, 0, -100, -100, -100};
    const double y[] = {-100, -100, 0, 100, 100, 100, 0, -100};
    for (int i = 0; i < 8; ++i) check(marking::Direction(x[i], y[i], 24) == i, "eight directions");
    check(marking::Direction(0, 0, 24) == -1, "center cancels");
    check(marking::Direction(20, 0, 24) == -1, "inside dead zone");
    check(marking::Direction(24, 0, 24) == 2, "dead zone boundary");
    check(marking::Direction(0.01, -100, 24) == 0, "north wrap clockwise");
    check(marking::Direction(-0.01, -100, 24) == 0, "north wrap counterclockwise");
    check(marking::Direction(std::numeric_limits<double>::quiet_NaN(), 0, 24) == -1, "invalid input cancels");
    check(!marking::CrossedThreshold(3, 4, 10), "click jitter");
    check(marking::CrossedThreshold(6, 8, 10), "drag threshold");
    // Sweep every angle to catch wraparound and reversed screen axes.
    for (int deg = 0; deg < 360; ++deg)
    {
        const double rad = deg * marking::kPi / 180.0;
        check(marking::Direction(std::sin(rad) * 100, -std::cos(rad) * 100, 24) ==
            ((deg + 22) / 45) % 8, "full angular sweep");
    }
    // Regression: cards must remain symmetric, match their gesture sectors,
    // and never overlap across every supported radius and center size.
    for (int requested = 70; requested <= 180; ++requested)
        for (int deadZone = 12; deadZone <= 80; ++deadZone)
        {
            const int radius = marking::MenuRadius(requested, deadZone);
            for (int i = 0; i < 8; ++i)
            {
                const auto a = marking::MenuPosition(i, radius);
                const auto opposite = marking::MenuPosition((i + 4) % 8, radius);
                check(a.x == -opposite.x && a.y == -opposite.y, "opposite cards mirror");
                check(marking::Direction(a.x, a.y, deadZone) == i, "card matches gesture direction");
                check(std::abs(a.x) >= deadZone + marking::kTileWidth / 2 + marking::kTileGap ||
                    std::abs(a.y) >= deadZone + marking::kTileHeight / 2 + marking::kTileGap,
                    "card clears center");
                for (int j = i + 1; j < 8; ++j)
                {
                    const auto b = marking::MenuPosition(j, radius);
                    check(std::abs(a.x - b.x) >= marking::kTileWidth + marking::kTileGap ||
                        std::abs(a.y - b.y) >= marking::kTileHeight + marking::kTileGap,
                        "cards have a visible gap");
                }
            }
        }
    for (int maxWidth : {44,64,92,128,180,240,320})
        for (int deadZone : {12,24,80})
        {
            const int radius=marking::MenuRadius(70,deadZone,maxWidth);
            for (int i=0;i<8;++i)
                for (int j=i+1;j<8;++j)
                {
                    const auto a=marking::MenuPosition(i,radius),b=marking::MenuPosition(j,radius);
                    check(std::abs(a.x-b.x)>=maxWidth+marking::kTileGap ||
                        std::abs(a.y-b.y)>=marking::kTileHeight+marking::kTileGap,"adaptive cards remain separated");
                }
            for (int count : {0,1,3,32})
                for (int i=0;i<count;++i)
                {
                    const auto row=marking::ExtraButtonRect(i,radius,maxWidth);
                    check(row.Contains(0,row.y+row.height/2),"lower button center hit");
                    check(!row.Contains(row.x-1,row.y+1),"outside lower button misses");
                    check(!row.Contains(0,row.y+row.height),"row gap is not clickable");
                    check(row.y>=radius+marking::kTileHeight/2+marking::kTileGap,"list is below radial buttons");
                }
        }
    check(marking::RoundedCoverage(0.5,0.5,80,30,7)==0,"rounded corner transparent");
    check(marking::RoundedCoverage(40,15,80,30,7)==1,"rounded center opaque");
    check(marking::RoundedCoverage(0.5,0.5,48,48,24)==0,"circle outside transparent");
    check(marking::RoundedCoverage(24,24,48,48,24)==1,"circle center filled");
    check(marking::ScaledIconSize(18,13,24,true)==33,"24px text enlarges default icon to 33px");
    check(marking::ScaledIconSize(18,13,13,true)==18,"returning to reference font restores icon without rounding drift");
    check(marking::ScaledIconSize(18,13,24,false)==18,"independent icon size does not follow text");
    check(marking::ScaledIconSize(36,24,12,true)==18,"manual icon edit becomes the proportional reference");
    check(marking::ScaledIconSize(64,10,28,true)==64 && marking::ScaledIconSize(12,28,10,true)==12,"scaled icons stay within supported limits");
    check(marking::ModeContextFor(101,101,102,103)==marking::kPointMode,"point editing selects point menu bank");
    check(marking::ModeContextFor(102,101,102,103)==marking::kEdgeMode,"edge editing selects edge menu bank");
    check(marking::ModeContextFor(103,101,102,103)==marking::kPolygonMode,"polygon editing selects polygon menu bank");
    for (int mode:{0,104,200}) check(marking::ModeContextFor(mode,101,102,103)==marking::kObjectMode,"object, model and other editing modes use object bank");
    for (const char* name:{"#$9 Rigid Body","#$5 Rigid Body","#$10  Rigid Body","#$1 #$20 Rigid Body"})
        check(std::string(name+marking::MenuMarkerPrefix(name))=="Rigid Body","native sorting metadata is removed before displaying command names");
    check(marking::MenuMarkerPrefix(nullptr)==0,"null command name has no sorting prefix");
    for (const char* name:{"","#","#$","Rigid Body","Price #$1","#$name","# $1 Text"})
        check(marking::MenuMarkerPrefix(name)==0,"ordinary names and malformed markers are retained");
    std::vector<std::string> order={"Spline","Mesh","Generator"};
    check(marking::MoveListItem(order,2,-1) && order==std::vector<std::string>({"Spline","Generator","Mesh"}),"lower-menu move retains command and payload order");
    check(marking::MoveListItem(order,1,1) && order==std::vector<std::string>({"Spline","Mesh","Generator"}),"moving down restores original order");
    check(!marking::MoveListItem(order,0,-1) && !marking::MoveListItem(order,2,1) && !marking::MoveListItem(order,-1,1),"list boundaries never move outside the configured items");
    std::vector<marking::MenuOffset> lowerSizes(8,{120,32});
    lowerSizes.insert(lowerSizes.end(),{{60,32},{80,40},{120,36}});
    marking::UniformButtonSizes(lowerSizes,8);
    for (size_t i=0;i<8;++i) check(lowerSizes[i].x==120 && lowerSizes[i].y==32,"uniform lower list leaves radial buttons unchanged");
    for (size_t i=8;i<lowerSizes.size();++i) check(lowerSizes[i].x==120 && lowerSizes[i].y==40,"lower list shares longest width and greatest height");
    std::vector<marking::MenuOffset> emptySizes;
    marking::UniformButtonSizes(emptySizes);
    check(emptySizes.empty(),"empty button list remains empty");
    for (int height : {24,32,48,64,96})
        for (int width : {44,120,240,480})
            for (int deadZone : {12,25,80})
            {
                const int radius=marking::MenuRadius(70,deadZone,width,height);
                for (int i=0;i<8;++i)
                    for (int j=i+1;j<8;++j)
                    {
                        const auto a=marking::MenuPosition(i,radius),b=marking::MenuPosition(j,radius);
                        check(std::abs(a.x-b.x)>=width+marking::kTileGap ||
                            std::abs(a.y-b.y)>=height+marking::kTileGap,"custom sizes remain separated");
                    }
                for (int corner : {0,7,24,48})
                {
                    check(marking::RoundedCoverage(width/2.0,height/2.0,width,height,corner)==1,"custom corner keeps button center");
                    check(marking::RoundedCoverage(-1,height/2.0,width,height,corner)==0,"custom corner stays inside bounds");
                }
                const auto row=marking::ExtraButtonRect(2,radius,width,height);
                check(row.Contains(0,row.y+height/2.0),"custom-size list hit");
                check(!row.Contains(0,row.y+height+1),"custom-size list gap cancels");
            }
    bool optimize=false;
    for (const auto& name:marking::kCommandTitles)
        if (std::strcmp(name.en,"Optimize")==0 && std::strcmp(name.zh,"优化")==0) optimize=true;
    check(optimize,"Optimize bilingual translation exists");
    // Submenu regression: expanding a parent must not execute it or a nearby
    // radial command while the mouse crosses the path into the child grid.
    std::vector<marking::RootTarget> roots;
    for (int i=0;i<8;++i)
    {
        const auto p=marking::MenuPosition(i,134);
        roots.push_back({{p.x-60.0,p.y-16.0,120,32},i==2});
    }
    roots.push_back({{-60,200,120,32},true});
    const marking::ButtonRect bounds{-194,-150,388,382},view{-600,-400,1400,1000};
    std::vector<marking::MenuOffset> fieldSizes(14,{130,32});
    fieldSizes[3]={160,48};
    const auto popup=marking::SubmenuLayout(fieldSizes,2,roots[8].rect,bounds,view);
    check(popup.buttons.size()==14,"all fourteen field buttons are laid out");
    check(popup.bounds.x>=bounds.x+bounds.width+marking::kTileGap,"submenu sits outside root buttons");
    for (size_t i=0;i<popup.buttons.size();++i)
    {
        const auto& a=popup.buttons[i];
        check(popup.bounds.Contains(a.x,a.y) && popup.bounds.Contains(a.x+a.width-1,a.y+a.height-1),"child is inside panel");
        for (size_t j=i+1;j<popup.buttons.size();++j)
        {
            const auto& b=popup.buttons[j];
            check(a.x+a.width<=b.x || b.x+b.width<=a.x || a.y+a.height<=b.y || b.y+b.height<=a.y,"submenu children do not overlap");
        }
    }
    auto hit=marking::SelectMenu(0,216,24,roots,-1,{});
    check(hit.root==8 && hit.open==8 && hit.child==-1,"hover expands lower parent without selecting a child");
    const auto& child=popup.buttons[5];
    hit=marking::SelectMenu(child.x+child.width/2,child.y+child.height/2,24,roots,8,popup);
    check(hit.root==8 && hit.open==8 && hit.child==5,"child under pointer is selected exactly");
    hit=marking::SelectMenu(popup.bounds.x+4,popup.bounds.y+4,24,roots,8,popup);
    check(hit.open==8 && hit.child==-1,"submenu header cancels command selection");
    hit=marking::SelectMenu(popup.buttons[0].x+10,popup.buttons[0].y+popup.buttons[0].height+1,24,roots,8,popup);
    check(hit.open==8 && hit.child==-1,"gap between children never runs down command");
    hit=marking::SelectMenu(130,216,24,roots,8,popup);
    check(hit.open==8 && hit.child==-1,"travel corridor keeps submenu open");
    hit=marking::SelectMenu(0,0,24,roots,8,popup);
    check(hit.open==-1 && hit.root==-1 && hit.child==-1,"returning to center closes submenu and cancels");
    hit=marking::SelectMenu(0,-134,24,roots,8,popup);
    check(hit.open==-1 && hit.root==0,"moving onto another root command closes submenu");
    hit=marking::SelectMenu(500,550,24,roots,8,popup);
    check(hit.root==-1 && hit.child==-1,"outside submenu never falls back to angular command");
    hit=marking::SelectMenu(0,-60,24,roots,-1,{});
    check(hit.root==0 && hit.open==-1,"ordinary fast radial gestures remain unchanged");
    hit=marking::SelectMenu(60,0,24,roots,-1,{});
    check(hit.root==2 && hit.open==-1,"submenu does not open before reaching its actual button");
    hit=marking::SelectMenu(134,0,24,roots,-1,{});
    check(hit.open==2 && hit.child==-1,"radial submenu parent can also expand");
    const marking::ButtonRect rightEdgeView{-800,-400,1050,900};
    const auto flipped=marking::SubmenuLayout(fieldSizes,2,roots[8].rect,bounds,rightEdgeView);
    check(flipped.bounds.x+flipped.bounds.width<=bounds.x-marking::kTileGap,"submenu flips left near right viewport edge");
    for (int columns:{1,2,3,4})
        for (int count:{0,1,14,64,128})
        {
            const auto grid=marking::SubmenuLayout(std::vector<marking::MenuOffset>(count,{120,32}),columns,roots[8].rect,bounds,view);
            check(grid.buttons.size()==static_cast<size_t>(count),"custom submenu retains every configured item");
            check(std::isfinite(grid.bounds.x) && std::isfinite(grid.bounds.y),"empty and large menus have finite placement");
        }
    check(sizeof(marking::kNativeMenus)/sizeof(marking::kNativeMenus[0])==30,"object, tag, selection, shading, effector and tool categories exist");
    for (const auto& preset:marking::kNativeMenus)
    {
        check(preset.count>0 && preset.count<=128,"native category fits configured item limit");
        for (int i=0;i<preset.count;++i)
        {
            check(preset.commands[i]>0,"native category contains executable command IDs");
            for (int j=i+1;j<preset.count;++j) check(preset.commands[i]!=preset.commands[j],"native categories deduplicate commands");
        }
    }
    const auto contains=[](int action,int command)
    {
        if (const auto* preset=marking::NativePreset(action))
            for (int i=0;i<preset->count;++i) if (preset->commands[i]==command) return true;
        return false;
    };
    check(contains(-8,12196) && contains(-8,5178),"spline menu includes text and empty spline commands");
    check(contains(-9,13039) && contains(-9,5159),"mesh menu includes empty polygon and cube commands");
    check(contains(-18,5700) && contains(-18,1062953),"animation tags include align to path and field driver");
    check(contains(-19,180000041) && contains(-29,1059982),"Bullet and current simulation tags remain separate");
    check(marking::NativePreset(-7)->count==14,"Field is one submenu preset containing fourteen fields");
    check(contains(-31,1011192) && contains(-31,1011180),"Select includes loop and ring selection");
    check(marking::NativePreset(-32)->count==11,"Shading includes native viewport shading and wire modes");
    check(contains(-33,1019234) && contains(-33,1018643),"Effector includes plain and random effectors");
    check(contains(-34,200000088) && contains(-35,14039),"Tools and Mesh Modeling contain native commands");
    std::vector<marking::MenuOffset> namedSizes={{64,32},{100,40},{240,36},{80,32},{120,32}};
    marking::UniformButtonSizes(namedSizes);
    for (int columns:{1,2,3,4})
    {
        const auto uniform=marking::SubmenuLayout(namedSizes,columns,roots[8].rect,bounds,{-600,-400,2400,1200});
        for (size_t i=0;i<uniform.buttons.size();++i)
        {
            const auto& button=uniform.buttons[i];
            check(button.width==240 && button.height==40,"all submenu columns share the longest label size");
            const auto edgeHit=marking::SelectMenu(button.x+button.width-1,button.y+button.height/2,24,roots,8,uniform);
            check(edgeHit.child==static_cast<int>(i),"expanded short-label button is clickable across its full width");
            if (i+columns<uniform.buttons.size())
                check(button.y+button.height+marking::kListGap<=uniform.buttons[i+columns].y,"uniform submenu rows keep their click gap");
        }
    }
    const auto largeTitle=marking::SubmenuLayout(fieldSizes,2,roots[8].rect,bounds,view,56);
    check(largeTitle.buttons[0].y>=largeTitle.bounds.y+64,"larger fonts do not overlap submenu title and first row");
    // A viewport edge is not a desktop edge. Menus use the monitor work area,
    // including monitors left of or above the primary display.
    const marking::ButtonRect desktopMenu{-210,-150,420,620};
    for (const marking::ButtonRect work : {marking::ButtonRect{0,0,1920,1040},
            marking::ButtonRect{-1920,-200,1920,1080},marking::ButtonRect{1920,0,1280,720}})
        for (double px : {work.x,work.x+work.width/2,work.x+work.width-1})
            for (double py : {work.y,work.y+work.height/2,work.y+work.height-1})
            {
                const auto placed=marking::PlaceOnScreen(px,py,desktopMenu,work);
                check(placed.x+desktopMenu.x*placed.scale>=work.x+7.99,"screen left edge keeps every button visible");
                check(placed.y+desktopMenu.y*placed.scale>=work.y+7.99,"screen top edge keeps every button visible");
                check(placed.x+(desktopMenu.x+desktopMenu.width)*placed.scale<=work.x+work.width-7.99,"screen right edge keeps every button visible");
                check(placed.y+(desktopMenu.y+desktopMenu.height)*placed.scale<=work.y+work.height-7.99,"screen bottom edge keeps lower list and hint visible");
                const auto& target=roots[6].rect;
                const double sx=placed.x+(target.x+target.width/2)*placed.scale;
                const double sy=placed.y+(target.y+target.height/2)*placed.scale;
                const auto selected=marking::SelectMenu((sx-placed.x)/placed.scale,(sy-placed.y)/placed.scale,24,roots,-1,{},false);
                check(selected.root==6,"a shifted menu selects the button under its visible screen position");
            }
    const auto untouched=marking::PlaceOnScreen(900,350,desktopMenu,{0,0,1920,1080});
    check(untouched.x==900 && untouched.y==350 && untouched.scale==1,"central menus retain the gesture origin and size");
    check(marking::SelectMenu(900,-100,24,roots,-1,{},false).root==-1,"outside the initiating viewport empty space never executes a radial command");
    const auto exactOutside=marking::SelectMenu(roots[2].rect.x+10,roots[2].rect.y+10,24,roots,-1,{},false);
    check(exactOutside.open==2,"an actual submenu button can open across a viewport boundary");
    for (int count : {1,8,32})
    {
        const auto lower=marking::LowerButtonsOnScreen(std::vector<marking::MenuOffset>(count,{140,40}),180,360);
        check(lower.size()==static_cast<size_t>(count),"screen-fitted lower lists retain every button");
        for (const auto& r:lower) check(r.y+r.height<=540,"long lower lists use columns instead of passing the bottom edge");
    }
    for (int count : {1,32,128})
    {
        const marking::ButtonRect monitor{-300,-200,900,620};
        const auto fitted=marking::SubmenuLayout(std::vector<marking::MenuOffset>(count,{240,40}),1,roots[8].rect,bounds,monitor,44,true);
        check(fitted.buttons.size()==static_cast<size_t>(count),"screen-fitted palettes retain every child");
        check(fitted.bounds.x>=monitor.x && fitted.bounds.y>=monitor.y &&
            fitted.bounds.x+fitted.bounds.width<=monitor.x+monitor.width &&
            fitted.bounds.y+fitted.bounds.height<=monitor.y+monitor.height,"large palettes fit the monitor work area");
        for (int i=0;i<count;++i)
        {
            const auto& r=fitted.buttons[i];
            check(marking::SelectMenu(r.x+r.width/2,r.y+r.height/2,24,roots,8,fitted,false).child==i,
                "screen-fitted children take precedence over root buttons behind the palette");
        }
    }
    const auto transparent=marking::PremultipliedPixel(200,100,50,0);
    const auto opaque=marking::PremultipliedPixel(20,40,60,255);
    check(transparent==0 && marking::AlphaOver(transparent,opaque)==opaque,"transparent rounded corners preserve the desktop beneath them");
    check(marking::AlphaOver(opaque,0)==opaque,"native layer preserves opaque text and icons");
    const auto half=marking::PremultipliedPixel(200,100,50,128);
    const auto blended=marking::AlphaOver(half,opaque);
    check((blended>>24)==255 && ((blended>>16)&255)==110,"native layer uses premultiplied alpha over existing tiles");
    std::printf("Gesture, layout, submenu navigation, masks, names and screen overlay: %s\n", failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}

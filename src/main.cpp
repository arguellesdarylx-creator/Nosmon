#include "bn_core.h"
#include "bn_keypad.h"
#include "bn_random.h"
#include "bn_string.h"
#include "bn_vector.h"
#include "bn_color.h"
#include "bn_bg_palettes.h"
#include "bn_sprite_ptr.h"
#include "bn_sprite_text_generator.h"
#include "common_variable_8x16_sprite_font.h"

namespace
{
    enum Kind { FLAME, TIDE, LEAF, SPARK };

    struct Species
    {
        const char* name;
        Kind kind;
        int hp;
        int atk;
        int def;
        const char* move;
        int power;
    };

    // 0-3 are starters, 4-7 are wild only
    const Species SPECIES[] = {
        {"Emberpup", FLAME, 20, 9, 6, "Cinder Bite", 14},
        {"Aquabit", TIDE, 22, 8, 7, "Splash Dash", 14},
        {"Sprigle", LEAF, 21, 8, 8, "Vine Snap", 14},
        {"Zapkit", SPARK, 18, 10, 5, "Static Nip", 15},
        {"Mossrat", LEAF, 16, 7, 5, "Leaf Gnaw", 12},
        {"Dripfin", TIDE, 17, 7, 6, "Bubble Jab", 12},
        {"Cindermoth", FLAME, 15, 8, 4, "Ash Flutter", 12},
        {"Voltmite", SPARK, 14, 9, 4, "Spark Sting", 13},
    };

    const char* const KIND_NAME[] = {"Flame", "Tide", "Leaf", "Spark"};

    struct Monster
    {
        int sp;
        int level;
        int hp;
        int xp;
    };

    int max_hp(const Monster& m)
    {
        return SPECIES[m.sp].hp + m.level * 3;
    }

    Monster make_monster(int sp, int level)
    {
        Monster m;
        m.sp = sp;
        m.level = level;
        m.xp = 0;
        m.hp = max_hp(m);
        return m;
    }

    bn::random rng;
    bn::vector<bn::sprite_ptr, 112> sprites;
    bn::sprite_text_generator* gen = nullptr;
    bn::vector<Monster, 6> party;
    int potions = 3;
    int orbs = 5;

    // 2 = super effective, 0 = not very effective, 1 = normal
    int effect(Kind a, Kind d)
    {
        if((a == FLAME && d == LEAF) || (a == LEAF && d == TIDE) || (a == TIDE && d == FLAME))
        {
            return 2;
        }

        if((a == LEAF && d == FLAME) || (a == TIDE && d == LEAF) || (a == FLAME && d == TIDE))
        {
            return 0;
        }

        return 1;
    }

    int damage(const Monster& att, const Monster& def, int e)
    {
        const Species& a = SPECIES[att.sp];
        const Species& d = SPECIES[def.sp];
        int base = (a.atk + att.level * 2) * a.power / (d.def + def.level + 10);

        if(e == 2)
        {
            base *= 2;
        }
        else if(e == 0)
        {
            base /= 2;
        }

        base += rng.get_int(3);
        return base < 1 ? 1 : base;
    }

    void show(const char* l1, const char* l2 = "", const char* l3 = "", const char* l4 = "")
    {
        sprites.clear();
        const char* lines[4] = {l1, l2, l3, l4};

        for(int i = 0; i < 4; ++i)
        {
            if(lines[i][0] != '\0')
            {
                gen->generate(-112, -56 + i * 20, lines[i], sprites);
            }
        }
    }

    void wait_a()
    {
        do
        {
            bn::core::update();
            rng.update();
        }
        while(! bn::keypad::a_pressed());
    }

    void message(const char* l1, const char* l2 = "", const char* l3 = "")
    {
        show(l1, l2, l3, "(A)");
        wait_a();
    }

    bn::string<40> status(const Monster& m)
    {
        bn::string<40> s;
        s.append(SPECIES[m.sp].name);
        s.append(" Lv");
        s.append(bn::to_string<8>(m.level));
        s.append(" HP");
        s.append(bn::to_string<8>(m.hp));
        s.append("/");
        s.append(bn::to_string<8>(max_hp(m)));
        return s;
    }

    int first_alive()
    {
        for(int i = 0; i < party.size(); ++i)
        {
            if(party[i].hp > 0)
            {
                return i;
            }
        }

        return -1;
    }

    void heal_all()
    {
        for(Monster& m : party)
        {
            m.hp = max_hp(m);
        }
    }

    // returns true if the defender fainted
    bool strike(Monster& att, Monster& def)
    {
        const Species& s = SPECIES[att.sp];
        int e = effect(s.kind, SPECIES[def.sp].kind);
        int d = damage(att, def, e);
        def.hp -= d;

        if(def.hp < 0)
        {
            def.hp = 0;
        }

        bn::string<40> l1;
        l1.append(s.name);
        l1.append(" used");
        bn::string<40> l2;
        l2.append(s.move);
        l2.append("! -");
        l2.append(bn::to_string<8>(d));
        l2.append(" HP");
        message(l1.c_str(), l2.c_str(), e == 2 ? "Super effective!" : (e == 0 ? "Not very effective" : ""));
        return def.hp == 0;
    }

    void gain_xp(Monster& m, int amount)
    {
        bn::string<40> l1;
        l1.append(SPECIES[m.sp].name);
        l1.append(" got ");
        l1.append(bn::to_string<8>(amount));
        l1.append(" XP!");
        message(l1.c_str());
        m.xp += amount;

        while(m.xp >= m.level * 10)
        {
            m.xp -= m.level * 10;
            ++m.level;
            m.hp += 3;
            bn::string<40> l2;
            l2.append(SPECIES[m.sp].name);
            l2.append(" grew to Lv");
            l2.append(bn::to_string<8>(m.level));
            l2.append("!");
            message(l2.c_str());
        }
    }

    void battle()
    {
        int lead = first_alive();
        int lvl = party[lead].level + rng.get_int(3) - 1;

        if(lvl < 2)
        {
            lvl = 2;
        }

        Monster foe = make_monster(4 + rng.get_int(4), lvl);
        bn::string<40> intro;
        intro.append("A wild ");
        intro.append(SPECIES[foe.sp].name);
        intro.append(" appeared!");
        message(intro.c_str(), KIND_NAME[SPECIES[foe.sp].kind]);

        while(true)
        {
            int ai = first_alive();

            if(ai < 0)
            {
                message("All your Nosmon", "fainted...", "You rest at camp.");
                heal_all();
                return;
            }

            Monster& me = party[ai];
            bn::string<40> l1 = status(me);
            bn::string<40> l2 = status(foe);
            show(l1.c_str(), l2.c_str(), "A Fight   B Potion", "L Orb     R Run");

            bool acted = false;
            bool foe_acts = true;

            while(! acted)
            {
                bn::core::update();
                rng.update();

                if(bn::keypad::a_pressed())
                {
                    acted = true;

                    if(strike(me, foe))
                    {
                        bn::string<40> w;
                        w.append("Wild ");
                        w.append(SPECIES[foe.sp].name);
                        w.append(" fainted!");
                        message(w.c_str());
                        gain_xp(me, foe.level * 6 + 4);
                        return;
                    }
                }
                else if(bn::keypad::b_pressed())
                {
                    acted = true;

                    if(potions <= 0)
                    {
                        message("No Potions left!");
                        foe_acts = false;
                    }
                    else
                    {
                        --potions;
                        me.hp += 20;

                        if(me.hp > max_hp(me))
                        {
                            me.hp = max_hp(me);
                        }

                        message("Used a Potion!", "+20 HP");
                    }
                }
                else if(bn::keypad::l_pressed())
                {
                    acted = true;

                    if(orbs <= 0)
                    {
                        message("No Capture Orbs left!");
                        foe_acts = false;
                    }
                    else if(party.full())
                    {
                        message("Your team is full!");
                        foe_acts = false;
                    }
                    else
                    {
                        --orbs;
                        int chance = 25 + 65 * (max_hp(foe) - foe.hp) / max_hp(foe);

                        if(rng.get_int(100) < chance)
                        {
                            bn::string<40> c;
                            c.append("Gotcha! ");
                            c.append(SPECIES[foe.sp].name);
                            c.append(" joined!");
                            message(c.c_str());
                            party.push_back(foe);
                            return;
                        }

                        message("It broke free!");
                    }
                }
                else if(bn::keypad::r_pressed())
                {
                    acted = true;

                    if(rng.get_int(2) == 0)
                    {
                        message("Got away safely!");
                        return;
                    }

                    message("Couldn't escape!");
                }
            }

            if(foe_acts)
            {
                if(strike(foe, me))
                {
                    bn::string<40> f;
                    f.append(SPECIES[me.sp].name);
                    f.append(" fainted!");
                    message(f.c_str());
                }
            }
        }
    }

    int choose_starter()
    {
        int pick = 0;
        bool redraw = true;

        while(true)
        {
            if(redraw)
            {
                bn::string<40> t;
                t.append(KIND_NAME[SPECIES[pick].kind]);
                t.append(" - ");
                t.append(SPECIES[pick].move);
                show("Choose your Nosmon:", SPECIES[pick].name, t.c_str(), "<  >  then A");
                redraw = false;
            }

            bn::core::update();
            rng.update();

            if(bn::keypad::left_pressed())
            {
                pick = (pick + 3) % 4;
                redraw = true;
            }
            else if(bn::keypad::right_pressed())
            {
                pick = (pick + 1) % 4;
                redraw = true;
            }
            else if(bn::keypad::a_pressed())
            {
                return pick;
            }
        }
    }
}

int main()
{
    bn::core::init();
    bn::bg_palettes::set_transparent_color(bn::color(2, 3, 9));

    bn::sprite_text_generator text_generator(common::variable_8x16_sprite_font);
    text_generator.set_left_alignment();
    gen = &text_generator;

    show("N O S M O N", "An original GBA", "creature adventure", "Press A");
    wait_a();

    int starter = choose_starter();
    party.push_back(make_monster(starter, 5));

    bn::string<40> hi;
    hi.append(SPECIES[starter].name);
    hi.append(" joins you!");
    message(hi.c_str(), "Explore the tall grass", "and catch them all!");

    bool redraw = true;

    while(true)
    {
        if(redraw)
        {
            int ai = first_alive();
            bn::string<40> l1 = status(party[ai]);
            bn::string<40> l2;
            l2.append("Orbs ");
            l2.append(bn::to_string<8>(orbs));
            l2.append(" Potions ");
            l2.append(bn::to_string<8>(potions));
            l2.append(" Team ");
            l2.append(bn::to_string<8>(party.size()));
            show("NOSMON CAMP", l1.c_str(), l2.c_str(), "A Explore  START Rest");
            redraw = false;
        }

        bn::core::update();
        rng.update();

        if(bn::keypad::a_pressed())
        {
            battle();
            redraw = true;
        }
        else if(bn::keypad::start_pressed())
        {
            heal_all();
            message("Your team rested", "and is fully healed!");
            redraw = true;
        }
    }
}

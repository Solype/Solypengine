#include "NetReceiveSystem.hpp"
#include "Effects.hpp"
#include "SoldierSystem.hpp"
#include <algorithm>

using namespace tactical;

void NetReceiveSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<net::NetworkReceiveSystem>().before<SoldierSystem>();
}

void NetReceiveSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto locked = sys.resource<Level>().operator->();
    Level& level = *locked.operator->();
    if (level.mode == net::Mode::Server)
        serve(sys, command, level);
    else if (level.mode == net::Mode::Client)
        follow(sys, command, level);
}

void NetReceiveSystem::serve(Accessor& sys, ecs::Command& command, Level& level)
{
    auto state = sys.resource<ecs::EngineState>();
    if (auto events = sys.event<net::PeerEvent>(); events.is_valid() && state.is_valid())
        for (net::PeerEvent const& event : events->read()) {
            for (auto [entity, owner, soldier] : sys.query<net::Owner, Soldier>())
                if (owner.client == event.client && owner.client != 0)
                    command.delete_entity(entity);
            if (event.kind != net::PeerEvent::Kind::Connected)
                continue;
            state->between_frames.push_back([client = event.client](ecs::registry& reg) {
                auto network = reg.resource<net::Network>();
                auto const clients = network->server()->clients();
                if (std::ranges::find(clients, client) == clients.end())
                    return;
                Level& level = *reg.resource<Level>().operator->().operator->();
                ecs::entity const entity = reg.create_entity();
                ecs::Transform transform = at(start_of(level.building, client));
                reg.emplace_component<ecs::GlobalTransform>(entity, placed(transform));
                reg.emplace_component<ecs::Transform>(entity, std::move(transform));
                add_soldier(reg, entity);
                reg.emplace_component<net::Owner>(entity, net::Owner{ client });
                reg.emplace_component<net::Replicated>(entity);
                reg.emplace_component<net::InputBuffer>(entity);
                // What already broke: at no speed, nothing flies off.
                for (net::Bytes const& message : write_broken({ .round = level.round, .by = 0, .direction = {}, .speed = 0.0f, .blocks = level.gone }))
                    network->send_to(client, net::Channel::Reliable, message);
            });
        }
    auto messages = sys.event<net::Message>();
    if (!messages.is_valid() || !state.is_valid())
        return;
    for (net::Message const& message : messages->read()) {
        std::vector<Moved> moves;
        if (!message.data.empty() && message.data[0] == wire::kMoved && read_moved(message.data, moves)) {
            for (auto [entity, owner, soldier] : sys.query<net::Owner, Soldier>())
                if (owner.client == message.client && owner.client != 0)
                    for (Moved const& moved : moves)
                        if (soldier.moves.empty() || moved.tick > soldier.moves.back().tick) {
                            soldier.moves.push_back(moved);
                            if (soldier.moves.size() > 64)
                                soldier.moves.pop_front();
                        }
            continue;
        }
        if (Style style; read_style(message.data, style)) {
            for (auto [entity, owner, soldier, weapon, health] : sys.query<net::Owner, Soldier, Weapon, Health>())
                if (owner.client == message.client && owner.client != 0) {
                    soldier.state.style = style;
                    // shortcut: a tampered client gets full magazines by asking for another one, only allow it once per building if that matters.
                    if (weapon.loadout != style.loadout)
                        equip(weapon, health, style.loadout);
                }
            continue;
        }
        // Only once it is over: one doesn't end it for the others.
        if (message.data.size() != 2 || message.data[0] != wire::kBuild || !(level.won() || level.lost))
            continue;
        state->between_frames.push_back([round = level.round, again = message.data[1] != 0](ecs::registry& reg) {
            Level const& level = *reg.resource<Level>().operator->().operator->();
            // Several asked for it.
            if (level.round == round)
                build_level(reg, again ? level.seed : random_seed());
        });
    }
}

void NetReceiveSystem::follow(Accessor& sys, ecs::Command& command, Level& level)
{
    auto state = sys.resource<ecs::EngineState>();
    for (auto [entity, mission] : sys.query<Mission>()) {
        level.other_version = level.other_version || mission.other_version;
        if (mission.round == 0 || !state.is_valid())
            continue;
        if (mission.round != level.round) {
            state->between_frames.push_back([round = mission.round, seed = mission.seed](ecs::registry& reg) {
                if (reg.resource<Level>()->round != round)
                    build_level(reg, seed, round);
            });
            continue;
        }
        level.time = mission.time;
        level.targets = mission.targets;
        level.targets_down = mission.targets_down;
        level.shots = mission.shots;
        level.shots_hit = mission.shots_hit;
        level.lost = mission.lost;
    }

    if (auto messages = sys.event<net::Message>(); messages.is_valid())
        for (net::Message const& message : messages->read()) {
            if (message.data.empty())
                continue;
            std::vector<Effect> effects;
            Broken broken;
            if (message.data.front() == wire::kEffects && read_effects(message.data, effects) && level.round != 0)
                for (Effect const& effect : effects)
                    show(sys, command, level, effect);
            else if (message.data.front() == wire::kBroken && read_broken(message.data, broken))
                level.waiting.push_back(std::move(broken));
        }
    // Those of the next building wait for it.
    std::vector<Broken> later;
    for (Broken& broken : level.waiting) {
        if (broken.round > level.round) {
            later.push_back(std::move(broken));
            continue;
        }
        if (broken.round < level.round)
            continue;
        std::vector<Building::Block> out;
        for (glm::ivec3 const block : broken.blocks)
            if (Material const material = level.building.at(block); material != Material::None) {
                out.push_back({ block, material, level.building.finish_at(block) });
                level.building.set(block, Material::None);
            }
        if (broken.speed > 0.0f && !out.empty()) {
            throw_blocks(command, out, broken.direction, broken.speed);
            play_at(sys, level, level.sounds.impact, block_center(out.front().at), 0.5f, 2500.0f);
        }
    }
    level.waiting = std::move(later);
    correct(sys, level);
}

void NetReceiveSystem::show(Accessor& sys, ecs::Command& command, Level& level, Effect const& effect)
{
    auto& own = sys.get<net::Owner>(level.player);
    bool const mine = own && own->client == effect.by && effect.by != 0;
    glm::vec3 const way = effect.to - effect.from;
    switch (effect.kind) {
        case Effect::Kind::Shot:
        case Effect::Kind::Pellet:
            // Already seen and heard.
            if (mine)
                return;
            [[fallthrough]];
        case Effect::Kind::RobotShot:
            if (effect.kind != Effect::Kind::Pellet) {
                play_at(sys, level, level.sounds.shot, effect.from, 0.9f, 5000.0f);
                flash(command, effect.from, 400.0f, 0.05f);
            }
            if (glm::length(way) > 1.0f)
                tracer(command, effect.from, glm::normalize(way), glm::length(way));
            if (glm::length(effect.normal) > 0.5f) {
                play_at(sys, level, level.sounds.impact, effect.to, 0.5f, 2500.0f);
                leave_mark(command, level, effect.to, effect.normal);
            }
            return;
        case Effect::Kind::Hit:
            play_at(sys, level, level.sounds.hit, effect.to, 0.8f, 2500.0f);
            sparks(command, effect.to, effect.normal);
            return;
        case Effect::Kind::Strike:
            play_at(sys, level, level.sounds.smash, effect.to, 0.9f, 2000.0f);
            return;
        case Effect::Kind::Blast:
            flash(command, effect.to + effect.normal * 40.0f, 1200.0f, 0.12f);
            play_at(sys, level, level.sounds.breach, effect.to, 1.0f, 8000.0f);
            return;
        case Effect::Kind::Pierce: {
            glm::ivec3 const block = block_behind(effect.from, effect.normal);
            // Broken since, or not a way.
            if (level.building.at(block) == Material::None || glm::length(way) < 0.5f)
                return;
            // Its own player's went in at once.
            if (!mine)
                leave_mark(command, level, effect.from, effect.normal);
            leave_exit(command, level, block, level.building.through(block, effect.from, glm::normalize(way)));
            return;
        }
    }
}

void NetReceiveSystem::correct(Accessor& sys, Level& level)
{
    auto& soldier = sys.get<Soldier>(level.player);
    auto& transform = sys.get<ecs::Transform>(level.player);
    auto& weapon = sys.get<Weapon>(level.player);
    auto& stance = sys.get<Stance>(level.player);
    auto& health = sys.get<Health>(level.player);
    if (!soldier || !transform || !weapon || !stance || !health || soldier->state.round != level.round || level.round == 0)
        return;
    SoldierState const& said = soldier->state;
    if (said.health < health->left) {
        health->hurt = 1.0f;
        health->from = said.hurt_from;
        if (auto sounds = sys.resource<audio::SoundQueue>(); sounds.is_valid())
            sounds->play(level.sounds.hurt, { .volume = 0.8f, .pitch = random_between(0.95f, 1.05f) });
    }
    health->left = said.health;
    if (weapon->loadout != said.style.loadout) {
        equip(*weapon, *health, said.style.loadout);
        for (Predicted& predicted : level.predicted) {
            predicted.slot = weapon->slot;
            predicted.ammo = weapon->ammo;
            predicted.spare = weapon->spare;
        }
    }
    weapon->charges = said.charges;
    soldier->stealth = static_cast<Soldier::Stealth>(said.stealth);
    soldier->can_take_down = said.can_take_down;
    soldier->notice = said.notice;
    soldier->notices = said.notices;
    soldier->hits = said.hits;

    if (said.input_tick <= level.corrected_tick)
        return;
    level.corrected_tick = said.input_tick;
    Predicted was = level.predicted[said.input_tick % level.predicted.size()];
    if (was.tick != said.input_tick)
        return;
    // Off by that much then, so now too. A little at a time, unless it is far.
    glm::vec3 error = said.position - was.position;
    float const off = glm::length(error);
    bool const far = off > 100.0f;
    if (off < 0.5f)
        error = glm::vec3(0.0f);
    else if (!far)
        error *= 0.3f;
    // The other gun than it thought: since then too.
    if (said.slot != was.slot) {
        swap(*weapon);
        std::swap(was.ammo, was.spare);
        for (Predicted& predicted : level.predicted)
            if (predicted.tick > said.input_tick) {
                predicted.slot = 1 - predicted.slot;
                std::swap(predicted.ammo, predicted.spare);
            }
    }
    // By slot: it may have changed hands since.
    std::array<int, 2> rounds{ said.ammo - was.ammo, said.spare - was.spare };
    if (said.slot == 1)
        std::swap(rounds[0], rounds[1]);
    auto const right = [&](int slot, int& ammo, int& spare) {
        ammo += rounds[static_cast<std::size_t>(slot)];
        spare += rounds[static_cast<std::size_t>(1 - slot)];
    };
    if (error != glm::vec3(0.0f)) {
        glm::vec3 const position = transform->get_local_position() + error;
        if (far) {
            transform->teleport(position);
            stance->climb = 0.0f;
        } else {
            transform->set_local_position(position);
            stance->climb_from += error;
            stance->climb_to += error;
        }
    }
    right(weapon->slot, weapon->ammo, weapon->spare);
    weapon->ammo = std::clamp(weapon->ammo, 0, gun_of(*weapon).magazine);
    weapon->spare = std::clamp(weapon->spare, 0, kGuns[gun_in(weapon->loadout, 1 - weapon->slot)].magazine);
    // What was predicted since had the same error.
    for (Predicted& predicted : level.predicted)
        if (predicted.tick > said.input_tick) {
            predicted.position += error;
            right(predicted.slot, predicted.ammo, predicted.spare);
        }
}

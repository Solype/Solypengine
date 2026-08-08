#pragma once

#include <list>
#include <unordered_map>
#include <vector>
#include "ecs/SystemManager.hpp"

namespace ecs {

class SystemRunner {
public:
    explicit SystemRunner(SystemManager& manager);

    void run(float dt, SystemContext& sys_con);

private:
    // Calcule (si pas déjà fait) le nombre de dépendances actives d'un
    // nœud, et le met en cache. Appelé paresseusement, seulement quand
    // le nœud est rencontré pour la première fois.
    std::size_t& get_or_init_counter(SystemManager::NodeRef const& node);

    void execute_node(SystemManager::NodeRef const& node, float dt, SystemContext& sys_con);
    void finish_system(ISystem* sys);
    void notify_relying(std::vector<SystemManager::NodeRef> const& relying);

    bool is_node_active(SystemManager::NodeRef const& ref) const;
    std::size_t count_active_deps(SystemManager::NodeRef const& node) const;
    std::size_t& group_members_remaining(std::string const& name);

    SystemManager& _manager;

    std::unordered_map<SystemManager::NodeRef, std::size_t> _depCounter;      // dépendances restantes, initialisé à la volée
    std::unordered_map<std::string, std::size_t> _groupMembersRemaining;      // membres restants, initialisé à la volée

    std::list<SystemManager::NodeRef> _ready;
};

} // namespace ecs

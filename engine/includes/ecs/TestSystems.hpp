#include "ecs/BaseSystem.hpp"
#include "ecs/Command.hpp"
#include <iostream>
#include <string>
#include <thread>

namespace test {

class DummyComponent
{
    public:
    std::string name;
};

// System bidon générique : affiche juste son nom à chaque run(), avec
// un délai artificiel optionnel pour simuler du travail et rendre les
// éventuels problèmes d'ordonnancement plus visibles.
class DummySystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<DummyComponent>>> {
public:
    explicit DummySystem(std::string name, int fakeWorkMs = 0)
        : _name(std::move(name)), _fakeWorkMs(fakeWorkMs)
    {
    }

    void execute(float dt, Accessor  sys_con, ecs::Command &command) override
    {
        (void)dt;
        (void)sys_con;
        if (_fakeWorkMs > 0) {
            std::cout << "going to sleep for " << _fakeWorkMs << "ms" <<  std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(_fakeWorkMs));
        }

        std::cout << "[run] " << _name << std::endl;
    }

    const std::string& name() const { return _name; }

private:
    std::string _name;
    int _fakeWorkMs;
};

// Variante qui compte combien de fois elle a tourné, utile pour
// vérifier qu'un system désactivé ne s'exécute jamais.
class CountingSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>> {
public:
    explicit CountingSystem(std::string name) : _name(std::move(name)) {}

    void execute(float dt, Accessor accessor, ecs::Command &command) override
    {
        ++_count;
        std::cout << "[run] " << _name << " (call #" << _count << ")" << std::endl;
    }

    int call_count() const { return _count; }

private:
    std::string _name;
    int _count = 0;
};

// Variante qui lève une exception, pour tester la robustesse du runner
// face à un system qui plante (à activer volontairement dans un test
// dédié, désactivée par défaut dans le scénario principal).
class ThrowingSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>> {
public:
    explicit ThrowingSystem(std::string name) : _name(std::move(name)) {}

    void execute(float dt, Accessor accessor, ecs::Command &command) override
    {
        std::cout << "[run] " << _name << " -> about to throw" << std::endl;
        throw std::runtime_error(_name + " failed on purpose");
    }

private:
    std::string _name;
};

} // namespace test

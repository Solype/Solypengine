#include "Descriptions.hpp"
#include "Bullet.hpp"
#include "Enemy.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "Prop.hpp"
#include "Stats.hpp"

void bullethell::describe_components(ecs::registry& reg)
{
    using namespace bullethell;

    reg.describe_component<Enemy>()
        .field("shoot_timer", &Enemy::shoot_timer).step(0.01f)
        .field("landed", &Enemy::landed);
    reg.describe_component<Dying>()
        .field("remaining", &Dying::remaining).step(0.01f)
        .read_only("started", &Dying::started);
    reg.describe_component<PlayerBullet>();
    reg.describe_component<EnemyBullet>();
    reg.describe_component<Health>()
        .field("current", &Health::current).range(0.0f, 1000.0f)
        .field("max", &Health::max).range(1.0f, 1000.0f)
        .field("invulnerable_timer", &Health::invulnerable_timer).step(0.01f);
    reg.describe_component<Prop>();
    reg.describe_component<PropLook>()
        .enumeration("kind", &PropLook::kind, { "Crate", "Ball", "Screen" })
        .field("size", &PropLook::size);
    reg.describe_component<ArenaState>()
        .read_only("survived_time", &ArenaState::survived_time)
        .read_only("kills", &ArenaState::kills)
        .read_only("night", &ArenaState::night)
        .read_only("auto_spawn", &ArenaState::auto_spawn);
    reg.describe_component<Gun>()
        .field("cooldown", &Gun::cooldown).step(0.01f);
    reg.describe_component<PlayerAvatar>();
    reg.describe_component<AvatarDressed>();
    reg.describe_component<AvatarPart>()
        .read_only("avatar", &AvatarPart::avatar);
}

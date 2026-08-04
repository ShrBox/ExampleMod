#include "mod/ExampleMod.h"

#include "Config.h"
#include "ll/api/Config.h"
#include "ll/api/command/CommandHandle.h"
#include "ll/api/command/CommandRegistrar.h"
#include "ll/api/data/KeyValueDB.h"
#include "ll/api/event/EventBus.h"
#include "ll/api/event/command/ServerCommandRegisterEvent.h"
#include "ll/api/event/player/PlayerJoinEvent.h"
#include "ll/api/event/player/PlayerUseItemEvent.h"
#include "ll/api/form/ModalForm.h"
#include "ll/api/mod/RegisterHelper.h"


namespace example_mod {

namespace {
Config                                config;
std::unique_ptr<ll::data::KeyValueDB> playerDb;
} // namespace

ExampleMod& ExampleMod::getInstance() {
    static ExampleMod instance;
    return instance;
}

bool ExampleMod::load() { // 会被LeviLamina加载所有模组
    // Called by LeviLamina when loading all mods
    auto& logger = getSelf().getLogger();
    logger.debug("Loading...");
    // 加载或初始化配置文件
    // Load or initialize configurations
    const auto& configFilePath = getSelf().getConfigDir() / "config.json";
    if (!ll::config::loadConfig(config, configFilePath)) {
        logger.warn("Cannot load configurations from {}", configFilePath);
        logger.info("Saving default configurations");

        if (!ll::config::saveConfig(config, configFilePath)) {
            logger.error("Cannot save default configurations to {}", configFilePath);
        }
    }

    // 初始化数据库
    // Initialize databases
    const auto& playerDbPath = getSelf().getDataDir() / "players";
    playerDb                 = std::make_unique<ll::data::KeyValueDB>(playerDbPath);

    return true;
}

bool ExampleMod::enable() { // 会被LeviLamina启用所有模组时调用
    // Called by LeviLamina when enabling all mods
    auto& logger = getSelf().getLogger();
    logger.debug("Enabling..."); // 向控制台以DEBUG等级输出日志
                                 // Output a DEBUG level log message to the console
    using namespace ll::
        event; // 提前使用命名空间以精简代码，比如ll::event::EventBus可以直接写成EventBus，ll::event::command::ServerCommandRegisterEvent可以直接写成command::ServerCommandRegisterEvent
               // Use the namespace in advance to simplify the code. For example, ll::event::EventBus can be written as
               // EventBus, and ll::event::command::ServerCommandRegisterEvent can be written as
               // command::ServerCommandRegisterEvent

    auto& bus = EventBus::getInstance(); // EventBus是单例，通过getInstance()方法获取实例
                                         // EventBus is a singleton, and its
                                         // instance is obtained through the
                                         // getInstance() method

    bus.emplaceListener<
        command::ServerCommandRegisterEvent>([&logger](
                                                 command::ServerCommandRegisterEvent&
                                             ) { // 以lambda表达式注册事件监听器，参数为ServerCommandRegisterEvent的引用
        // Register an event listener using a lambda expression, with the parameter being a reference to
        // ServerCommandRegisterEvent

        auto& command =
            ll::command::CommandRegistrar::getInstance(
                false
            ) // CommandRegistrar是单例，通过getInstance()方法获取实例，参数表示是否为客户端侧指令，传入false表示为服务端
              // CommandRegistrar is a singleton, and its instance is obtained through the getInstance()
              // method. The parameter indicates whether the command is a client-side command. Passing
              // false means it is a server-side command
                .getOrCreateCommand(
                    "suicide",
                    "Commits suicide.",
                    CommandPermissionLevel::Any
                ); // 获取或创建指令，第一个参数为指令名称，第二个参数为指令描述，会出现在客户端的指令提示以及服务端的help中，第三个参数为最低指令权限等级
                   // Get or create a command. The first parameter is the command name,
                   // the second parameter is the command description, which appears in client command
                   // suggestions and the server help, and the third parameter is the minimum required
                   // command permission level

        command.overload().execute([&logger](
                                       CommandOrigin const& origin,
                                       CommandOutput&       output
                                   ) { // 重载指令并且注册指令回调
            // Add a command overload and register the command callback

            auto* entity = origin.getEntity(); // 通过CommandOrigin获取执行指令的实体对象
                                               // Get the entity executing the command through CommandOrigin

            if (entity == nullptr
                || !entity->isPlayer()) { // 如果实体对象为空指针或实体对象并非玩家
                                          // If the entity pointer is null or the entity is not a player

                output.error(
                    "Only players can commit suicide"
                ); // 通过CommandOutput向控制台/命令方块等非玩家对象输出错误
                   // Output an error message to non-player command sources such as the console or
                   // command blocks through CommandOutput

                return;
            }

            auto* player = static_cast<Player*>(
                entity
            ); // 将实体对象转为玩家对象，因为在Minecraft中玩家对象继承自实体对象，且在上文我们已经判断过实体为玩家了
               // Cast the entity object into a Player object, because in Minecraft player objects
               // inherit from entities, and we have already verified that the entity is a player above

            player->kill(); // 调用kill()方法杀死玩家
                            // Call the kill() method to kill the player

            logger.info(
                "{} killed themselves",
                player->getRealName()
            ); // 向控制台输出玩家自杀了
               // Output a message to the console indicating that the player committed suicide
        });
    });

    bus.emplaceListener<ll::event::player::PlayerJoinEvent>([&doGiveClockOnFirstJoin = config.doGiveClockOnFirstJoin,
                                                             &logger,
                                                             &playerDb =
                                                                 playerDb](ll::event::player::PlayerJoinEvent& event) {
        if (doGiveClockOnFirstJoin) {    // 判断是否需要在玩家首次加入时给予钟
            auto& player = event.self(); // 获取玩家对象
                                         // Get the player object

            const auto& uuid = player.getUuid(); // 获取玩家的UUID
                                                 // Get the player's UUID

            // 检查玩家之前是否加入过
            // Check if the player has joined before
            if (!playerDb->get(uuid.asString())) {

                // 构造ItemStack对象
                // Construct the ItemStack object
                ItemStack itemStack("minecraft::clock", 1, 0, nullptr);
                // 给玩家的背包添加ItemStack对象
                // Add the ItemStack object to the player's inventory
                player.add(itemStack);

                // 需要刷新玩家的背包来让玩家看得见钟
                // Must refresh inventory to see the clock
                player.refreshInventory();

                // 标记玩家已加入过
                // Mark the player as joined
                if (!playerDb->set(uuid.asString(), "true")) {
                    logger.error("Cannot mark {} as joined in database", player.getRealName());
                }

                // 以INFO等级向控制台输出日志，表示玩家首次加入并给予了钟
                // Output an INFO level log message to the console indicating that the player has joined for the
                logger.info("First join of {}! Giving them a clock", player.getRealName());
            }
        }
    });

    bus.emplaceListener<ll::event::PlayerUseItemEvent>([enableClockMenu = config.enableClockMenu,
                                                        &logger](ll::event::PlayerUseItemEvent& event) {
        if (enableClockMenu) {
            auto& player = event.self();    // 获取玩家对象
                                            //  Get the player object
            auto& itemStack = event.item(); // 获取玩家使用的物品对象
                                            //  Get the item object used by the player

            if (itemStack.getRawNameId() == "clock") { // 如果物品是钟
                                                       // If the item is a clock
                using namespace ll::form;              // 使用ll::form命名空间以简化代码
                                                       // Use the ll::form namespace to simplify the code
                // 构造ModalForm对象，传入标题、内容、上方按钮文本、下方按钮文本
                // Construct a ModalForm object, passing in the title, content, upper button text, and lower button text
                ModalForm form("Warning", "Are you sure you want to kill yourself?", "Yes", "No");

                // 发送ModalForm给玩家，并注册回调函数
                // Send the ModalForm to the player and register a callback function
                form.sendTo(player, [&logger](Player& player, ModalFormResult res, FormCancelReason) {
                    // 如果玩家选择了上方按钮（Yes），则杀死玩家
                    // If the player selected the upper button (Yes), kill the player
                    if (res.has_value() && res.value() == ModalFormSelectedButton::Upper) {
                        player.kill();

                        logger.info("{} killed themselves", player.getRealName());
                    }
                });
            }
        }
    });

    return true; // 返回true表明模组启用成功
                 // Return true to indicate that the mod was enabled successfully
}

bool ExampleMod::disable() {
    getSelf().getLogger().debug("Disabling...");
    // Code for disabling the mod goes here.
    return true;
}

} // namespace example_mod

LL_REGISTER_MOD(example_mod::ExampleMod, example_mod::ExampleMod::getInstance());

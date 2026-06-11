-- mod-battle-royale: custom tables
-- Run against your characters database:
--   mysql -u acore -p acore_characters < sql/characters_br_tables.sql

CREATE TABLE IF NOT EXISTS `custom_br_victories` (
    `guid`  INT UNSIGNED    NOT NULL COMMENT 'Character GUID',
    `wins`  INT UNSIGNED    NOT NULL DEFAULT 0 COMMENT 'Lifetime Battle Royale victories',
    PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Battle Royale victory tracking';

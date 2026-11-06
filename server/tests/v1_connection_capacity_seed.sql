USE guisan;

SET SESSION cte_max_recursion_depth = 60000;
SET @fixture_uid_start = 300001;
SET @fixture_uid_end = 350000;

START TRANSACTION;

DELETE FROM `friend_apply`
WHERE (`from_uid` BETWEEN @fixture_uid_start AND @fixture_uid_end)
   OR (`to_uid` BETWEEN @fixture_uid_start AND @fixture_uid_end);

DELETE FROM `friend`
WHERE (`self_id` BETWEEN @fixture_uid_start AND @fixture_uid_end)
   OR (`friend_id` BETWEEN @fixture_uid_start AND @fixture_uid_end);

DELETE FROM `user`
WHERE `uid` BETWEEN @fixture_uid_start AND @fixture_uid_end;

INSERT INTO `user`
    (`uid`, `name`, `email`, `password_hash`, `nick`, `desc`, `sex`, `icon`)
WITH RECURSIVE sequence AS (
    SELECT 0 AS n
    UNION ALL
    SELECT n + 1 FROM sequence WHERE n < 49999
)
SELECT
    @fixture_uid_start + n,
    CONCAT('capacity', @fixture_uid_start + n),
    CONCAT('capacity', @fixture_uid_start + n, '@perf.local'),
    'capacity-fixture-has-no-http-password',
    CONCAT('Capacity ', @fixture_uid_start + n),
    'Connection capacity performance fixture',
    MOD(n, 2) + 1,
    CONCAT(':/res/head_', MOD(n, 4) + 1, '.jpg')
FROM sequence;

COMMIT;

SELECT
    COUNT(*) AS fixture_users
FROM `user`
WHERE `uid` BETWEEN @fixture_uid_start AND @fixture_uid_end;

SELECT
    `id` AS user_id_sequence
FROM `user_id`;

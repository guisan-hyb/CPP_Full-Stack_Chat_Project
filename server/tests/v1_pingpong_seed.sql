USE guisan;

SET @fixture_uid_start = 200001;
SET @fixture_uid_end = 201000;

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
    SELECT n + 1 FROM sequence WHERE n < 999
)
SELECT
    @fixture_uid_start + n,
    CONCAT('pingpong', @fixture_uid_start + n),
    CONCAT('pingpong', @fixture_uid_start + n, '@perf.local'),
    'pingpong-fixture-has-no-http-password',
    CONCAT('PingPong ', @fixture_uid_start + n),
    'Ping-pong performance fixture',
    MOD(n, 2) + 1,
    CONCAT(':/res/head_', MOD(n, 4) + 1, '.jpg')
FROM sequence;

INSERT INTO `friend` (`self_id`, `friend_id`, `back`)
WITH RECURSIVE pair_sequence AS (
    SELECT 0 AS n
    UNION ALL
    SELECT n + 1 FROM pair_sequence WHERE n < 499
)
SELECT
    @fixture_uid_start + n * 2,
    @fixture_uid_start + n * 2 + 1,
    CONCAT('pingpong', @fixture_uid_start + n * 2 + 1)
FROM pair_sequence;

INSERT INTO `friend` (`self_id`, `friend_id`, `back`)
WITH RECURSIVE pair_sequence AS (
    SELECT 0 AS n
    UNION ALL
    SELECT n + 1 FROM pair_sequence WHERE n < 499
)
SELECT
    @fixture_uid_start + n * 2 + 1,
    @fixture_uid_start + n * 2,
    CONCAT('pingpong', @fixture_uid_start + n * 2)
FROM pair_sequence;

COMMIT;

SELECT
    COUNT(*) AS fixture_users
FROM `user`
WHERE `uid` BETWEEN @fixture_uid_start AND @fixture_uid_end;

SELECT
    COUNT(*) AS fixture_friend_rows
FROM `friend`
WHERE `self_id` BETWEEN @fixture_uid_start AND @fixture_uid_end;

SELECT
    `id` AS user_id_sequence
FROM `user_id`;

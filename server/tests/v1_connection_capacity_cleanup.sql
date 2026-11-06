USE guisan;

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

COMMIT;

SELECT
    COUNT(*) AS remaining_fixture_users
FROM `user`
WHERE `uid` BETWEEN @fixture_uid_start AND @fixture_uid_end;

SELECT
    `id` AS user_id_sequence
FROM `user_id`;

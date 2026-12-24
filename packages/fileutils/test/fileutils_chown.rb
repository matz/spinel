# FileUtils.chown, chown_R and install's owner: and group: were missing. The
# ids here are the ones the files have, so no privilege is needed.
require "fileutils"
require "tmpdir"

Dir.mktmpdir do |dir|
  Dir.chdir(dir) do
    uid = Process.uid
    gid = Process.gid
    FileUtils.mkdir_p("d/sub")
    FileUtils.touch(["a", "b", "d/sub/c"])
    File.symlink("gone", "link")

    p FileUtils.chown(uid, gid, "a")
    p FileUtils.chown(nil, nil, ["a", "b"])
    p FileUtils.chown(uid.to_s, gid.to_s, "link")   # the link itself
    p FileUtils.chown("root", nil, "a", noop: true)
    p FileUtils.chown_R(uid, nil, "d")
    p FileUtils.chown_R(uid, nil, "none", force: true)
    p FileUtils.chown_R(nil, nil, ["d", "link"])

    p FileUtils.chown("root", nil, "a", verbose: true, noop: true)
    p FileUtils.chown("root", "adm", ["a", "b"], verbose: true, noop: true)
    p FileUtils.chown(nil, 0, "a", verbose: true, noop: true)
    p FileUtils.chown(nil, nil, "a", verbose: true)
    p FileUtils.chown_R("root", nil, "d", verbose: true, noop: true, force: true)

    [["none", uid], ["a", "no-such-user"]].each do |path, user|
      begin
        FileUtils.chown(user, nil, path)
      rescue ArgumentError => e
        p e.message
      rescue => e
        p e.class
      end
    end
    begin
      FileUtils.chown(nil, "no-such-group", "a")
    rescue => e
      p e.class, e.message
    end
    begin
      FileUtils.chown_R(uid, nil, "none")
    rescue => e
      p e.class
    end

    FileUtils.install("a", "i", owner: uid, group: gid.to_s)
    p File.stat("i").uid == uid, File.stat("i").gid == gid
    FileUtils.install("a", "j", mode: 0600, owner: "root", group: "adm", preserve: true, verbose: true, noop: true)
    p File.exist?("j")
  end
end

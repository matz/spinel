# The last value of a list spread into spawn or exec is its options where it is a Hash.
require "tmpdir"
def status(pid) = (Process.wait(pid); $?.exitstatus)
def spawned(*argv) = status(spawn(*(argv + [{close_others: false}])))
def execed(*argv)
  status(fork do
    begin
      exec(*(argv + [{close_others: false}]))
    ensure
      exit!(127)
    end
  end)
end

p spawned("exit 3"), spawned(["/bin/sh", "other"], "-c", "test \"$0\" = other"), spawned({"A" => "5"}, "exit $A")
p execed("exit 3"), execed(["/bin/sh", "other"], "-c", "test \"$0\" = other"), execed({"A" => "5"}, "exit $A")
p execed("/bin/sh", "-c", "exit 6")

def plain(*argv) = status(spawn(*argv))
p plain("exit 1"), plain({"A" => "2"}, "exit $A"), plain("sh", "-c", "exit 7")
Dir.mktmpdir do |dir|
  file = File.join(dir, "out")
  p plain("echo out", {out: file}), File.read(file)
  p plain({"A" => "b"}, "echo $A; pwd | wc -l", {out: [file, "a"], chdir: dir}), File.read(file).split
  list = ["cat", {in: file, out: File::NULL}]
  p status(spawn(*list)), list.size
  p status(spawn("sh", *["-c", "exit 4", {chdir: "/"}]))
end
begin
  spawn(*[{"A" => "1"}])
rescue ArgumentError => e
  puts e.message
end

# An empty trailing splat leaves the preceding options in place.
tail = ["unused"].drop(1)
p status(spawn("test \"$PWD\" = /", {chdir: "/"}, *tail))

# Invalid option values are passed to runtime validation rather than dropped.
[
  ["exit 0", {chdir: 123}],
  ["exit 0", {rlimit_cpu: "bad"}],
  ["exit 0", {pgroup: "bad"}],
].each do |args|
  begin
    spawn(*args)
    puts "no error"
  rescue TypeError
    puts "TypeError"
  end
end
begin
  spawn("exit 0", {chdir: 123})
  puts "no error"
rescue TypeError
  puts "TypeError"
end

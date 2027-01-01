# Dir.home(user), File.expand_path("~user"), Etc's lookups and File.umask
# asked by several threads at once: each answer is the one a lone thread
# gets. Each lookup had answered in a static buffer that the others wrote,
# and File.umask had shown a reader the 0 that another reader sets.
require "etc"

home = Dir.home("root")
shell = Etc.getpwuid(0).shell
group = Etc.getgrgid(0).name

asks = [
  -> { Dir.home("root") == home },
  -> { File.expand_path("~root/x") == File.join(home, "x") },
  -> { File.expand_path("x", "~root") == File.join(home, "x") },
  -> { Etc.getpwuid(0).name == "root" && Etc.getpwuid(0).shell == shell },
  -> { Etc.getpwnam("root").uid == 0 },
  -> { Etc.getgrgid(0).name == group },
  -> { Etc.getgrnam(group).gid == 0 },
]
threads = 8.times.map do |t|
  Thread.new { 300.times.count { |i| !asks[(i + t) % asks.size].call } }
end
p threads.sum(&:value)

File.umask(0o022)
p 8.times.map { Thread.new { 2000.times.map { File.umask }.uniq } }.flat_map(&:value).uniq

begin
  Dir.home("no_such_user_here")
rescue ArgumentError => e
  puts e.message
end
begin
  File.expand_path("~no_such_user_here/x")
rescue ArgumentError => e
  puts e.message
end
begin
  Etc.getpwnam("no_such_user_here")
rescue ArgumentError => e
  puts e.message
end

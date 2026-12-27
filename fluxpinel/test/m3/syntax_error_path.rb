# SyntaxError#path is the file, or the name that eval got
require "tmpdir"
def path_of
  yield
rescue SyntaxError => e
  p e.path
end
path_of { eval("1 +", nil, "/x/y.rb", 3) }
path_of { eval("def x(", binding, "some name") }
path_of { "a".instance_eval("1 +", "inst.rb") }
path_of { String.class_eval("1 +", "cls.rb", 7) }
path_of { binding.eval("1 +", "bind.rb") }
path_of { puts eval("[1", nil, "a/b.rb") }
Dir.mktmpdir do |dir|
  bad = File.join(File.realpath(dir), "bad.rb")
  File.write(bad, "def x(\n")
  [-> { load bad }, -> { load(bad, true) }, -> { require bad }, -> { require_relative bad }].each do |l|
    l.call
  rescue SyntaxError => e
    p e.path == bad
  end
end
# a load by a relative path gives the whole one, links kept, and a bare name stays
Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  %w[m n].each { |n| Dir.mkdir(File.join(dir, n)) }
  %w[m/one n/two].each { |f| File.write(File.join(dir, "#{f}.rb"), "def x(\n") }
  File.symlink(File.join(dir, "m"), File.join(dir, "link"))
  Dir.chdir(File.join(dir, "n")) do
    ["./two.rb", "../m/one.rb", "two.rb", "../n/../m/./one.rb", "../link/one.rb", "#{dir}/n/../m/one.rb"].each do |f|
      load f
    rescue SyntaxError => e
      puts e.path.sub(dir, "DIR")
    end
    begin
      load "./two.rb", true
    rescue SyntaxError => e
      puts e.path.sub(dir, "DIR")
    end
  end
end
p SyntaxError.new("m").path
begin
  eval("1 +", nil, "kept.rb")
rescue SyntaxError => e
  p e.dup.path, e.exception("other").path, e.frozen?
end
begin
  raise "plain"
rescue => e
  p e.respond_to?(:path)
end

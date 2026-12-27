# A require that ran its file is done, whatever the file left in $LOAD_PATH; a
# to_path that changes the constants while an autoload is looked up
require "tmpdir"
def t
  p yield
rescue Exception => e
  # (less the Array a FrozenError shows: its directories are the run's own)
  puts "#{e.class}: #{e.message.lines.first.sub(/: \[.*/m, "")[0, 60]}"
end
class Place
  def initialize(dir, &b) = (@dir, @b = dir, b)
  def to_path = (@b.call; @dir)
end
Dir.mktmpdir do |d|
  File.write("#{d}/lp_done.rb", "$LOAD_PATH << 1\nputs \"ran\"\n")
  $LOAD_PATH.unshift(d)
  t { require "lp_done" }
  p $LOAD_PATH.pop
  t { require "lp_done" }

  module M
    Before = 1
    autoload :X, "nofeature_x"
    After = 2
  end
  n = 0
  $LOAD_PATH << Place.new(d) { M.send(:remove_const, :Before) if (n += 1) == 1 }
  t { M::X }
  p M.constants.sort
  $LOAD_PATH.pop

  M.autoload(:Z, "nofeature_z")
  k = 0
  $LOAD_PATH << Place.new(d) { k += 1; 100.times { |i| M.const_set("C#{k}_#{i}", i) } if k < 6 }
  t { M.autoload?(:Z) }
  t { defined?(M::Z) }
  t { M::Z }
  M.autoload(:W, "nofeature_w")
  t { M.module_eval("class W; end; W.name") }
  M.autoload(:V, "nofeature_v")
  t { M.module_eval("module V; end; V.name") }
  $LOAD_PATH.pop

  $LOAD_PATH.freeze
  t { $LOAD_PATH << "x" }
  t { require "lp_none" }
end

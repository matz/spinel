# A path of $LOAD_PATH holds no null byte, and a to_path can define the
# constant of an autoload while its feature is looked up
require "tmpdir"
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.lines.first[0, 100]}"; end
  puts "#{l} #{r.inspect[0, 160]}"
end
Place = Struct.new(:to_path)
# a path holds no null byte
t("nul") { $LOAD_PATH.replace(["x\0y"]); require("lp_nothing") }
t("nul object") { $LOAD_PATH.replace([Place.new("x\0y")]); require("lp_nothing") }
# a to_path that defines the constant of an autoload whose file is loaded
Dir.mktmpdir do |d|
  File.write("#{d}/lp_feature.rb", "")
  $LOAD_PATH.replace([d])
  require("lp_feature")
  module Auto; end
  %i[X Y Z U V W].each { |n| Auto.autoload(n, "lp_feature") }
  define = lambda do |n|
    done = false
    o = Object.new
    o.define_singleton_method(:to_path) { done ||= (Auto.const_set(n, 42) || true); "/nodir" }
    $LOAD_PATH.replace([o, d])
  end
  define.(:X); t("autoload read") { Auto::X }
  define.(:Y); t("autoload defined?") { defined?(Auto::Y) }
  define.(:Z); t("autoload const_get") { Auto.const_get(:Z) }
  # a question is false there, also with the constant defined
  define.(:U); t("autoload const_defined?") { Auto.const_defined?(:U) }
  define.(:V); t("autoload const_defined? own") { Auto.const_defined?(:V, false) }
  define.(:W); t("autoload const_defined? path") { Object.const_defined?("Auto::W") }
end

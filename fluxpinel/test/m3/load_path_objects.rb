# $LOAD_PATH holds any object, and a require takes its to_path
require "pathname"
require "tmpdir"
def t(l)
  r = begin; yield; rescue Exception => e; "#{e.class}: #{e.message.lines.first[0, 100]}"; end
  puts "#{l} #{r.inspect[0, 160]}"
end
Place = Struct.new(:to_path)
Dir.mktmpdir do |d0|
  d = File.realpath(d0)
  %w[a b c e].each { |n| Dir.mkdir("#{d}/#{n}"); File.write("#{d}/#{n}/lp_#{n}.rb", "LP_#{n.upcase} = #{n.inspect}") }
  t("push") { $LOAD_PATH << Pathname.new("#{d}/a"); [$LOAD_PATH.last.class, require("lp_a"), LP_A] }
  t("features") { $LOADED_FEATURES.last == "#{d}/a/lp_a.rb" }
  t("again") { require("lp_a") }
  o = Place.new("#{d}/b")
  t("to_path") { $LOAD_PATH.unshift(o); [$LOAD_PATH.first.equal?(o), require("lp_b")] }
  s = "#{d}/zz"
  t("mutate") { $LOAD_PATH.push(s); s.replace("#{d}/c"); require("lp_c") }
  t("delete") { $LOAD_PATH.delete(o).equal?(o) }
  t("include") { [$LOAD_PATH.include?(Pathname.new("#{d}/a")), $LOAD_PATH.include?("#{d}/a"), $LOAD_PATH.include?("#{d}/c")] }
  t("autoload") { $LOAD_PATH << Pathname.new("#{d}/e"); Object.autoload(:LP_E, "lp_e"); [Object.autoload?(:LP_E), LP_E] }
  n = $LOAD_PATH.size
  t("dup") { $LOAD_PATH.dup.size == n }
  t("own") { $LOAD_PATH.unshift(nil); r = [require("set"), require("thread"), Set[1].size]; $LOAD_PATH.shift; r }
  t("bad") { $LOAD_PATH << 1; require("lp_nothing") }
  t("bad2") { $LOAD_PATH.pop; $LOAD_PATH << nil; require("lp_nothing") }
  t("bad3") { $LOAD_PATH.pop; $LOAD_PATH << Object.new; require("lp_nothing") }
  $LOAD_PATH.pop
  calls = 0
  asked = Object.new
  asked.define_singleton_method(:to_path) { calls += 1; raise "asked" }
  t("autoload defines") { $LOAD_PATH << nil << asked; Object.autoload(:LP_N, "lp_nothing"); calls }
  $LOAD_PATH.pop(2)
  t("missing") { require("lp_nothing") }
  t("uniq") { $LOAD_PATH.concat([Pathname.new("#{d}/a")]); $LOAD_PATH.uniq!; $LOAD_PATH.grep(Pathname).size }
  t("map") { $LOAD_PATH.map(&:to_s).count { |x| x.start_with?(d) } }
  t("assign") { eval("$LOAD_PATH = []") }
  t("gv") { [global_variables.count(:$LOAD_PATH), global_variables.grep(/load_path/)] }
  t("select") { $LOAD_PATH.select! { |x| x.is_a?(String) }; $LOAD_PATH.grep(Pathname).size }
  t("stdlib") { require("shellwords") }
  save = $LOAD_PATH.dup
  t("replace") { $LOAD_PATH.replace(["#{d}/a"]); [$LOAD_PATH.size, (require("lp_q") rescue 1)] }
  t("clear") { $LOAD_PATH.clear; $LOAD_PATH.size }
  t("restore") { $LOAD_PATH.replace(save); $LOAD_PATH == save }
  t("inspect") { $LOAD_PATH.replace(["x", Pathname.new("y")]).inspect }
  # a to_path that changes the list is asked once for each entry it had
  grows = Object.new
  grows.define_singleton_method(:to_path) { $LOAD_PATH.unshift("#{d}/more") if $LOAD_PATH.size < 40; "#{d}/a" }
  t("grows") { $LOAD_PATH.replace([grows]); (require("lp_nothing") rescue $LOAD_PATH.size.between?(2, 40)) }
  t("freeze") { $LOAD_PATH.replace(["y"]).freeze; $LOAD_PATH << "x" }
end

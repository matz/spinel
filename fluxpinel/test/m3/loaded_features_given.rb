# a feature that the program adds to $LOADED_FEATURES, with no file
rescue_load = ->(&b) do
  b.call
rescue LoadError => e
  e.class
end
$LOADED_FEATURES << "/nowhere/abs.rb" << "/nowhere/native.bundle" << "plain_feature.rb" << "/nowhere/lib/in_path.rb"
p rescue_load.() { require "/nowhere/abs.rb" }, rescue_load.() { require "/nowhere/abs" }
p rescue_load.() { require_relative "/nowhere/abs" }
p rescue_load.() { require "/nowhere/native" }, rescue_load.() { require "/nowhere/native.bundle" }
p rescue_load.() { require "plain_feature" }, rescue_load.() { require "plain_feature.rb" }
p rescue_load.() { require "in_path" }
$LOAD_PATH << "/nowhere/lib"
p rescue_load.() { require "in_path" }
$LOADED_FEATURES << "#{__dir__}/not_there.rb"
p rescue_load.() { require_relative "not_there" }
p rescue_load.() { require "/nowhere/other" }
$LOADED_FEATURES.delete("/nowhere/abs.rb")
p rescue_load.() { require "/nowhere/abs" }
# each extension, as CRuby takes it on this system
def try_it(l)
  puts "#{l}: #{(yield).inspect}"
rescue LoadError => e
  puts "#{l}: LoadError"
end
%w[so bundle dll o rb dylib jar].each do |ext|
  base = "/nowhere/f_#{ext}"
  $LOADED_FEATURES << "#{base}.#{ext}"
  try_it("#{ext} plain") { require base }
  try_it("#{ext} itself") { require "#{base}.#{ext}" }
  try_it("#{ext} as so") { require "#{base}.so" }
  try_it("#{ext} as o") { require "#{base}.o" }
  try_it("#{ext} as bundle") { require "#{base}.bundle" }
  try_it("#{ext} as dll") { require "#{base}.dll" }
  try_it("#{ext} as rb") { require "#{base}.rb" }
end
# a name with no extension or a dot, and the directories of $LOAD_PATH
def le(n) = require(n)
$LOADED_FEATURES << "/nowhere/bare" << "/nowhere/v1.2" << "/nowhere/w1.2.rb" << "/nowhere/lib/q.rb" << "/nowhere/lib/r.jar"
%w[/nowhere/bare /nowhere/v1.2 /nowhere/w1.2 /nowhere/w1 q q.rb r r.jar].each { |n| try_it(n) { le(n) } }

# A require whose value is read activates the gem of its feature too.
def t(n)
  puts "#{n} #{yield.inspect}"
rescue LoadError => e
  puts "#{n} #{e.class}: #{e.message}"
end
r = require("json")
t(:assigned) { [r, gem("json")] }
p require("base64")
t(:argument) { gem("base64") }
puts "y" if require "securerandom"
t(:condition) { gem("securerandom") }
require("shellwords") && nil
t(:and) { gem("shellwords") }
require "strscan" rescue nil
t(:rescue_modifier) { gem("strscan") }
t(:in_block) { [[1].map { require "digest" }, gem("digest")] }
def load_it = require("stringio")
p load_it, load_it
t(:from_method) { gem("stringio") }
t(:any_version) { gem("csv", ">= 0") }

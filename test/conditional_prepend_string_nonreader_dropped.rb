module Loud; def upcase = "L:" + super; end
class String; prepend Loud if ARGV.empty?; end
puts "abc".upcase

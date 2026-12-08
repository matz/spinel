# CRuby's implicit String conversion reaches a private #to_str too: the
# module functions, the one-shot class methods, and Digest::Instance#==.
require "digest/bubblebabble"
require "digest/md5"

class PrivStr
  def initialize(s) = @s = s
  private def to_str = @s
end

puts Digest.hexencode(PrivStr.new("abc"))
puts Digest.bubblebabble(PrivStr.new("abc"))
puts Digest::MD5.hexdigest(PrivStr.new("abc"))
puts Digest::MD5.new.update("abc") == PrivStr.new("900150983cd24fb0d6963f7d28e17f72")
puts Digest::MD5.new.update("abc") == PrivStr.new("nope")

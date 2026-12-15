# A conditional with two raising arms produces no String. A nil argument
# to read still leaves a real String as the result of the call.
require "stringio"

class Labels
  attr_reader :name
  def initialize
    @name = "old"
  end
  def unavailable
    puts "attempt"
    raise "no label"
  end
  def reload(flag)
    @name = flag ? unavailable.upcase : unavailable.downcase
  end
  def read(io)
    @name = io.read(nil)
  end
end

labels = Labels.new
[true, false].each do |flag|
  begin
    labels.reload(flag)
  rescue RuntimeError => e
    p e.message, labels.name
  end
end
labels.read(StringIO.new("new"))
p labels.name

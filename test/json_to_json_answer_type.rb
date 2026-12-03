# A #to_json whose answer is an Integer, true or a Symbol raises TypeError
# with and without options, and under pretty_generate and dump.
require "json"

class I
  def to_json(*a) = 5
end

class T
  def to_json(*a) = true
end

class Y
  def to_json(*a) = :sym
end

[-> { JSON.generate([I.new]) },
 -> { JSON.generate([I.new], {}) },
 -> { JSON.generate(I.new, {}) },
 -> { JSON.generate([T.new], { space: " " }) },
 -> { JSON.generate([Y.new]) },
 -> { JSON.generate([Y.new], {}) },
 -> { JSON.pretty_generate([I.new]) },
 -> { JSON.pretty_generate({ "k" => Y.new }) },
 -> { JSON.dump([T.new]) }].each do |f|
  begin
    puts f.call
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end

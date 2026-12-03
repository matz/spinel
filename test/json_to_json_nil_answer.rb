# A #to_json whose answer is nil each time: JSON.generate, pretty_generate,
# dump and Array#to_json raise TypeError, as the generator does.
require "json"

class Foo
  def to_json(*a) = nil
end

class Exception
  def to_json(*a) = nil
end

[-> { JSON.generate([Foo.new]) },
 -> { JSON.generate({ "k" => Foo.new }) },
 -> { JSON.generate([Foo.new], { space: " " }) },
 -> { JSON.pretty_generate([Foo.new]) },
 -> { JSON.dump([Foo.new]) },
 -> { [Foo.new].to_json },
 -> { JSON.generate([RuntimeError.new("boom")]) }].each do |f|
  begin
    puts f.call
  rescue TypeError => e
    puts "TypeError: #{e.message}"
  end
end

# A path argument whose class has no to_path or to_str, a to_path that
# answers no String, or one that needs arguments, raises CRuby's error
# where the call runs; the lines before it run.
class NoConv
end

class IntPath
  def to_path = 1
end

class ArgPath
  def to_path(a) = "x"
end

class ArgsPath
  def to_path(a, b = 1) = "x"
end

class OptPath
  def to_path(a = 1) = "/"
end

puts "before"
[-> { File.exist?(NoConv.new) },
 -> { File.exist?(IntPath.new) },
 -> { File.exist?(ArgPath.new) },
 -> { File.exist?(ArgsPath.new) }].each do |f|
  begin
    p f.call
  rescue TypeError, ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
end
p File.exist?(OptPath.new)
puts "after"

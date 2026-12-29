# A reopened Time#to_s that gives nil does not hide a subclass's own to_s
# from puts.
class Time
  def to_s = nil
end
class T < Time
  def to_s = "child"
end
puts T.at(0)
puts "#{T.at(0)}"

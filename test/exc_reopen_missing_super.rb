# a hook with a super keeps the raise of a missing name
class StandardError
  def method_missing(name, *args) = name == :z ? 1 : super
end
begin
  StandardError.new("m").zork
rescue NoMethodError => e
  puts e.message, e.name.inspect
end

# A splatted File or Dir answers its own to_a ahead of one the program gives Object.
class Object
  def to_a = [:obj]
end
p [*File.open("/dev/null")]
p [*Dir.new("/")].include?(:obj)

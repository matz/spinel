puts "plug loads"
class Plug
  include Hooked if defined?(Hooked)
  def x = 1
end

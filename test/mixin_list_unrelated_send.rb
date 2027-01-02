module Walk
  def each = self
end
def dispatch(receiver, name, args)
  receiver.send(name, *args)
end
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p dispatch("abc", :include?, ["b"])
p Host.include?(A)

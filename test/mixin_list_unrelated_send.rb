module Walk
  def each = self
end
def dispatch(receiver, name, args)
  receiver.send(name, *args)
end
module Helper
  def forward(receiver, name, args)
    receiver.send(name, *args)
  end
end
module Other
  extend Helper
end
module A; end
class Host
  M = [A].freeze
  M.each { |m| include m }
end
p dispatch("abc", :include?, ["b"])
p Other.forward("abc", :include?, ["d"])
p Host.include?(A)

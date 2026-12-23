class Ghost
  def method_missing(n, *a, &b)
    return "ghost:#{n}:#{a.inspect}" if n.to_s.start_with?("g_")
    super
  end
  def respond_to_missing?(n, ip = false) = n.to_s.start_with?("g_") || super
end
class Ghost2 < Ghost; end
k = [Ghost, Ghost2].last
p k.new.send(:g_k)
mod = Module.new
p mod.class

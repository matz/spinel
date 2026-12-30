# Visibility-wrapped attr_reader / attr_accessor / attr (public, private, protected)
# and two-argument `attr :name, true/false` on exception subclasses.

class EPriv < StandardError
  private attr_reader :message
  def initialize(m) = @message = m
  def get_msg = message
end

class EPub < StandardError
  private
  public attr_reader :message, :code
  def hidden = :hidden
  public
  def initialize(m, c) = (@message = m; @code = c)
end

class EProt < StandardError
  protected attr_reader :message
  def initialize(m) = @message = m
  def peer_msg(other) = other.message
end

class EAttrTrue < StandardError
  attr :message, true
  def initialize(m) = @message = m
end

class EAttrFalse < StandardError
  attr "message", false
  def initialize(m) = @message = m
end

r1 = class ERet1 < StandardError
  def initialize(m) = @message = m
  public attr_reader :message
end

r2 = class ERet2 < StandardError
  def initialize(m) = @message = m
  attr :message, true
end

r3 = class ERet3 < StandardError
  def initialize(m) = @message = m
  attr :message, false
end

class EOther < StandardError
  private
  public attr_reader :to_s, :backtrace, :cause, :inspect
  def initialize(s, bt, c, ins)
    @to_s, @backtrace, @cause, @inspect = s, bt, c, ins
  end
end

p [:priv_in, EPriv.new("pm").get_msg]
begin
  EPriv.new("pm").message
rescue NoMethodError => nm
  p [:priv_err, nm.message.sub(/ for .*/, "")]
end

begin
  raise EPub.new("pubm", 42)
rescue => e
  p [:pub, e.message, e.code, EPub.public_instance_methods(false).sort, EPub.private_instance_methods(false).sort]
end

e1 = EProt.new("prot1")
e2 = EProt.new("prot2")
p [:prot_peer, e1.peer_msg(e2)]
begin
  e1.message
rescue NoMethodError => nm
  p [:prot_err, nm.message.sub(/ for .*/, "")]
end

begin
  raise EAttrTrue, "at1"
rescue => e
  p [:at1, e.message]
  e.message = "at2"
  p [:at2, e.message]
end

begin
  raise EAttrFalse, "af"
rescue => e
  p [:af, e.message, e.respond_to?(:message=)]
end

p [:rets, r1, r2, r3]
begin
  raise ERet1, "r1m"
rescue => e
  p [:eret1, e.message]
end
begin
  raise ERet2, "r2m"
rescue => e
  p [:eret2a, e.message]
  e.message = "r2m2"
  p [:eret2b, e.message]
end
begin
  raise ERet3, "r3m"
rescue => e
  p [:eret3, e.message]
end

begin
  raise EOther.new("ts", ["f:1"], "cs", "<ins>")
rescue => e
  p [:eother, e.to_s, e.backtrace, e.cause, e.inspect]
end

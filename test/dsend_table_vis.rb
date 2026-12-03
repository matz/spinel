# Visibility through a send by a computed name: send reaches a private or a
# protected method, public_send raises CRuby's NoMethodError for them.
class Safe
  def initialize(v) = @v = v
  def open = "open #{@v}"
  def peer(o) = o.send("se" + "cret")
  def same(o) = o.code == code
  private
  def secret = "secret #{@v}"
  def hidden(x) = "hidden #{x}"
  protected
  def code = @v * 2
end

class Vault < Safe
  public :hidden
end

objs = [Safe.new(1), Vault.new(2)]
%w[open secret code missing].each do |w|
  objs.each do |o|
    name = w.dup
    begin
      puts "send #{name}: #{o.send(name)}"
    rescue NoMethodError => e
      puts "send #{name}: #{e.class}: #{e.message}"
    end
    begin
      puts "public_send #{name}: #{o.public_send(name)}"
    rescue NoMethodError => e
      puts "public_send #{name}: #{e.class}: #{e.message}"
    end
  end
end
objs.each do |o|
  name = "hid" + "den"
  puts "send #{name}: #{o.send(name, 6)}"
  begin
    puts "public_send #{name}: #{o.public_send(name, 6)}"
  rescue NoMethodError => e
    puts "public_send #{name}: #{e.class}: #{e.message}"
  end
end
puts objs[0].peer(objs[1])
puts objs[0].same(Safe.new(1))

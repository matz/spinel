class Base
  def self.inherited(sub)
    super
    pick(sub, :bring)
  end

  def self.pick(sub, name) = public_send(name, sub)

  def self.bring(sub)
    puts "fetch #{sub}"
    require File.expand_path("#{sub.name.downcase}ug", __dir__) if sub.name == "Pl"
  end
end

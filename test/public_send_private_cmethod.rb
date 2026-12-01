class Bar
  private_class_method :new
  def self.mk_pub = (public_send(:new) rescue :rnew)
  def self.mk_self_pub = (self.public_send(:new) rescue :rself)
  def self.mk_msg
    public_send(:new)
  rescue NoMethodError => e
    e.message
  end
  def self.mk_send = send(:new).class.name
  def self.mk_bare = new.class.name
end

class Sub < Bar
  public_class_method :new
end

class OnlyPriv
  private_class_method :new
  def self.mk = (public_send(:new) rescue :ronly)
  def self.mk_self = (self.public_send(:new) rescue :ronly_self)
end

module M
  def self.secret = :ok
  private_class_method :secret
  def self.go = (public_send(:secret) rescue :rsecret)
  def self.go_self = (self.public_send(:secret) rescue :rself_secret)
  def self.go_msg
    public_send(:secret)
  rescue NoMethodError => e
    e.message
  end
  def self.go_send = send(:secret)
end

p [:pub, Bar.mk_pub]
p [:self_pub, Bar.mk_self_pub]
p [:msg, Bar.mk_msg]
p [:ext, (Bar.new rescue :rext)]
p [:ext_pub, (Bar.public_send(:new) rescue :rext_pub)]
p [:send, Bar.mk_send]
p [:bare, Bar.mk_bare]
p [:sub_new, Sub.new.class.name]
p [:sub_pub, Sub.mk_pub.class.name]
p [:sub_self_pub, Sub.mk_self_pub.class.name]
p [:only_priv, OnlyPriv.mk]
p [:only_priv_self, OnlyPriv.mk_self]
p [:dyn_bar, ([Bar, Sub].first.new rescue :rdyn_bar)]
p [:dyn_sub, ([Sub, Bar].first.new.class.name)]
p [:dyn_pub_bar, ([Bar, Sub].first.public_send(:new) rescue :rdyn_pub_bar)]
p [:dyn_pub_sub, ([Sub, Bar].first.public_send(:new).class.name)]
p [:mod_pub, M.go]
p [:mod_self_pub, M.go_self]
p [:mod_msg, M.go_msg]
p [:mod_send, M.go_send]

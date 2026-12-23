class String; def who = self.class; def me = self; end
class S2 < String; end
s = S2.new("a")
p s.who, s.me.class, s.me.equal?(s)
class Array; def who = self.class; def me = self; def kind = is_a?(S3); end
class S3 < Array; end
a = S3.new
p a.who, a.me.class, a.me.equal?(a)
class Hash; def who = self.class; end
class H3 < Hash; end
p H3.new.who
class Integer; def who = self.class; end
class StandardError; def who = self.class; end
class E3 < StandardError; end
p E3.new.who

# A send of the name with no block is a call of it with none: the parent
# class gets no `then` of its own, and the send stays Kernel's.
class Page
  def lit = self.then { 1 }
end
class Home < Page
  def then = :own
end
p Page.new.lit
p [Page.new, 1].first.public_send(:then).class
p [Page.new, 1].first.send(:yield_self).class

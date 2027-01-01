# spinel: reject-unsupported: which reads self, called on another receiver than main
# A default that reads self has the send's receiver for it in CRuby (5), where the def is compiled with main's self.
def top(x = self)
  yield x
end
5.send(:top) { |v| p v }

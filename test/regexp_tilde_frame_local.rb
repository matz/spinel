# ~re reads the method frame's own $_: nil until the method reads a line,
# and the caller's $_ is left as it was
RO = /o/
def only_tilde
  ~RO
end
def reader
  gets
  [~RO, $_]
end
def tilde_after_gets
  gets
  ~RO
end
gets
p only_tilde
p reader
p $_
p only_tilde
p tilde_after_gets
p $_

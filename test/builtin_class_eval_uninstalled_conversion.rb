# A conversion that a class_eval defines is not there until the block has run.
def install = Regexp.class_eval { def to_path = "p" }

def t(v)
  File.path(v)
rescue => e
  e.class
end

p t([/x/, "s"][0])
install if ARGV.size > 3
p t([/x/, "s"][0]), t(["s", /x/][0])
install
p t([/x/, "s"][0])

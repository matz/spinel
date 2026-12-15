# A rescue clause's path under a builtin namespace is looked up as CRuby
# does when an exception reaches it: a name Errno or Encoding does not
# hold raises NameError, a constant that holds no class (Float::INFINITY,
# IO::SEEK_SET, Math::PI) raises TypeError, and a module of the program
# that includes Errno or Math reaches their exception classes.

def try
  yield
rescue => e
  [:outer, e.class, e.message]
end

p(try { begin; raise "x"; rescue Errno::NOPE; :wrong; end })
p(try { begin; raise "x"; rescue Encoding::NOPE; :wrong; end })
p(try { begin; raise "x"; rescue Float::INFINITY; :wrong; end })
p(try { begin; raise "x"; rescue IO::SEEK_SET; :wrong; end })
p(try { begin; raise "x"; rescue Math::PI; :wrong; end })
p(try { begin; raise "x"; rescue ArgumentError, Float::NAN; :wrong; end })
p(try { begin; raise ArgumentError, "a"; rescue ArgumentError, Float::NAN; :first; end })
p(try { begin; File.read("/nonexistent/spinel_x"); rescue Errno::ENOENT => e; [:enoent, e.class]; end })
p(try { begin; raise Encoding::CompatibilityError, "c"; rescue Encoding::CompatibilityError; :ce; end })

module MyErrno; include Errno; end
module MyMath; include Math; end
p MyErrno::ENOENT
p MyErrno::ENOENT.equal?(Errno::ENOENT)
p MyMath::DomainError
p(try { begin; File.read("/nonexistent/spinel_x"); rescue MyErrno::ENOENT; :mine; end })
p(try { begin; File.read("/nonexistent/spinel_x"); rescue MyErrno::EACCES; :wrong; end }[1])
p(try { begin; Math.sqrt(-1); rescue MyMath::DomainError => e; [:domain, e.class]; end })
p(try { begin; raise "x"; rescue MyErrno::NOPE; :wrong; end })
p(try { Errno::NOPE })
p(try { Errno::EFOO.new })

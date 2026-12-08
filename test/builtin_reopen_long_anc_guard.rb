# Builtin reopenings with deep conditional mixin diamonds whose transitive
# ancestry guards exceed the inline guard limit must declare the memo buffer
# before calling named guard helpers on both outer and nested include arms.
module M0; end
module M1a; include M0 if ARGV.size < 10; end
module M1b; include M0 if ARGV.size < 10; end
module M2a; include M1a if ARGV.size < 10; include M1b if ARGV.size < 10; end
module M2b; include M1a if ARGV.size < 10; include M1b if ARGV.size < 10; end
module M3a; include M2a if ARGV.size < 10; include M2b if ARGV.size < 10; end
module M3b; include M2a if ARGV.size < 10; include M2b if ARGV.size < 10; end
module M4a; include M3a if ARGV.size < 10; include M3b if ARGV.size < 10; end
module M4b; include M3a if ARGV.size < 10; include M3b if ARGV.size < 10; end
module M5;  include M4a if ARGV.size < 10; include M4b if ARGV.size < 10; end

module N0; end
module N1a; include N0 if ARGV.size > 10; end
module N1b; include N0 if ARGV.size > 10; end
module N2a; include N1a if ARGV.size > 10; include N1b if ARGV.size > 10; end
module N2b; include N1a if ARGV.size > 10; include N1b if ARGV.size > 10; end
module N3a; include N2a if ARGV.size > 10; include N2b if ARGV.size > 10; end
module N3b; include N2a if ARGV.size > 10; include N2b if ARGV.size > 10; end
module N4a; include N3a if ARGV.size > 10; include N3b if ARGV.size > 10; end
module N4b; include N3a if ARGV.size > 10; include N3b if ARGV.size > 10; end
module N5;  include N4a if ARGV.size > 10; include N4b if ARGV.size > 10; end

class Integer
  prepend M5 if ARGV.size < 10
  prepend N5 if ARGV.size > 10
end

class String
  include M5 if ARGV.size < 10
  include N5 if ARGV.size > 10
end

p [1.is_a?(M0), "s".is_a?(M0), Integer.ancestors.include?(M0), String.ancestors.include?(M0)]
p [1.is_a?(N0), "s".is_a?(N0), Integer.ancestors.include?(N0), String.ancestors.include?(N0)]

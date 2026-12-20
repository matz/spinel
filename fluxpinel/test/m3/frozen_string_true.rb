# frozen_string_literal: true
# Adjacent literals with a static `#{}` are frozen; a `#{}` of another kind
# leaves the literal mutable.

p(("a" "#{'b'}").frozen?)
p(("a" "#{1}").frozen?)
p(("a" "#{x = 2}").frozen?)
p("a#{'b'}".frozen?)
p(("a" "b").frozen?)
p(("#{'a'}" "b").frozen?)
p("#{1}".frozen?)
p(("a" "#{'b'}" "c").frozen?)
p(("a" "#{"b#{1}"}").frozen?)
p("x".frozen?)

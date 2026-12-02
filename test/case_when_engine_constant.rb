# `when RUBY_ENGINE`, `when RUBY_VERSION`, `when RUBY_PLATFORM`: a bare
# constant that holds a String compares by value, as `when Float::INFINITY`
# does; read as a class name, the arm never matched. The same constant in an
# `in` pattern.
engine = RUBY_ENGINE.dup
case engine
when RUBY_ENGINE then p :engine
else p :else
end
version = RUBY_VERSION.dup
case version
when RUBY_PLATFORM then p :platform
when RUBY_ENGINE, RUBY_VERSION then p :version
else p :else
end
case "no such engine"
when RUBY_ENGINE then p :engine
else p :else
end
case engine
in RUBY_ENGINE then p :pattern
else p :else
end
x = [RUBY_PLATFORM, 1].find { |e| e.is_a?(String) }.to_s
case RUBY_PLATFORM.dup
when x then p :poly_or_string
else p :else
end

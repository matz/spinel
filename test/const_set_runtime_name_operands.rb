# A const_set of a name only the run gives (a loop's block variable on another receiver, which the
# class-body unroll does not cover, and a String the run builds) sets it, after its operands.
module Other; end
module M
  %w[Alpha Beta].each { |n| Other.const_set(n, n.size) }
end
p Other.constants.sort, Other.const_get("Al" + "pha".dup)
n = "Z#{ARGV.size}"
p Object.const_set(n, (puts "value"; 5)), Object.const_get(n)

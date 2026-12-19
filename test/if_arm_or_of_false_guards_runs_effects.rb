# a guard decided false whose receiver is a call still runs it: only the arm is left out
def probe
  puts :probe
  1
end
if probe.respond_to?(:initialize) || defined?(Missing)
  puts :unreachable
end
puts :done

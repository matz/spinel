# Dynamic at_exit table growth past 256 hooks, mid-drain growth across a
# power-of-two capacity boundary (256 -> 512), GC survival during drain, and
# strict LIFO ordering of every registered hook.
$log = []
expected = ["hook_254", "nested_3", "nested_2", "nested_1", "nested_0"] +
           253.downto(0).map { |i| "hook_#{i}" }

at_exit do
  puts "ok=#{$log == expected} count=#{$log.size}"
end

255.times do |i|
  label = "hook_#{i}"
  at_exit do
    $log << label
    if i == 254
      GC.start
      4.times do |j|
        nlabel = "nested_#{j}"
        at_exit do
          GC.start if j == 2
          $log << nlabel
        end
      end
    end
  end
end
GC.start

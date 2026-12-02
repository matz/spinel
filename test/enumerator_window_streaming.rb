# Enumerator#each_slice and #each_cons (both direct block form and chained
# `.each { ... }`) must stream groups lazily from the source Enumerator rather
# than draining it through to_a before the first block iteration.

# 1. Inline each_slice(1).each interleaves generator yields with block runs
trace1 = []
src1 = Enumerator.new do |y|
  trace1 << :first
  y << 1
  trace1 << :second
  y << 2
end
ret1 = src1.each_slice(1).each { |group| trace1 << group[0] }
p [:inline_slice_each, trace1, ret1.equal?(src1)]

# 2. Direct each_slice(1) { ... } interleaves generator yields with block runs
trace2 = []
src2 = Enumerator.new do |y|
  trace2 << :first
  y << 1
  trace2 << :second
  y << 2
end
ret2 = src2.each_slice(1) { |group| trace2 << group[0] }
p [:direct_slice, trace2, ret2.equal?(src2)]

# 3. Inline each_cons(2).each and direct each_cons(2) { ... } stream lazily
trace3 = []
src3 = Enumerator.new do |y|
  trace3 << :a; y << 1
  trace3 << :b; y << 2
  trace3 << :c; y << 3
end
ret3 = src3.each_cons(2).each { |g| trace3 << g }
p [:inline_cons_each, trace3, ret3.equal?(src3)]

trace4 = []
src4 = Enumerator.new do |y|
  trace4 << :a; y << 1
  trace4 << :b; y << 2
  trace4 << :c; y << 3
end
ret4 = src4.each_cons(2) { |g| trace4 << g }
p [:direct_cons, trace4, ret4.equal?(src4)]

# 4. Endless generator terminates on break for both inline .each and direct forms
endless = Enumerator.new do |y|
  i = 1
  loop do
    y << i
    i += 1
  end
end

out5 = []
r5 = endless.each_slice(2).each { |a, b| out5 << [a, b]; break :done5 if a >= 5 }
p [:endless_slice_each, out5, r5]

out6 = []
r6 = endless.each_slice(2) { |a, b| out6 << [a, b]; break :done6 if a >= 5 }
p [:endless_slice_direct, out6, r6]

out7 = []
r7 = endless.each_cons(2) { |a, b| out7 << [a, b]; break :done7 if a >= 3 }
p [:endless_cons_direct, out7, r7]

# 5. Array receivers keep working as before
p [:arr_slice, [1, 2, 3, 4, 5].each_slice(2).each { |g| g }.size]
p [:arr_cons, [1, 2, 3, 4].each_cons(2).each { |g| g }.size]

# 6. Materialized Enumerator receivers return the original Enumerator
p [:times_slice_direct, 7.times.each_slice(3) { }.inspect]
p [:times_slice_each, 7.times.each_slice(3).each { }.inspect]
p [:range_slice_direct, (1..5).each.each_slice(2) { |s| s }.inspect]
p [:range_slice_each, (1..5).each.each_slice(2).each { |s| s }.inspect]

# 7. Early exit (break, return, raise, throw, take/first) runs source generator ensure
def make_ensured_src(log, tag)
  Enumerator.new do |y|
    begin
      y << 1
      y << 2
      y << 3
    ensure
      log << :"ensured_#{tag}"
    end
  end
end

log = []
make_ensured_src(log, :slice_brk).each_slice(1) { |x| log << [:slice_brk, x]; break }
r_sbv = make_ensured_src(log, :slice_brkv).each_slice(1) { |x| break [:bv, x] }
log << [:slice_brkv, r_sbv]
make_ensured_src(log, :cons_brk).each_cons(2) { |x| log << [:cons_brk, x]; break }
make_ensured_src(log, :chain_slice).each_slice(1).each { |x| log << [:chain_slice, x]; break }
make_ensured_src(log, :chain_cons).each_cons(2).each { |x| log << [:chain_cons, x]; break }
make_ensured_src(log, :each_brk).each { |x| log << [:each_brk, x]; break }
def return_from_slice(log)
  make_ensured_src(log, :ret).each_slice(1) { |x| return [:ret, x] }
end
log << return_from_slice(log)
begin
  make_ensured_src(log, :raise).each_slice(1) { |_| raise "boom" }
rescue => e
  log << [:rescued, e.message]
end
log << [:caught, catch(:stop) { make_ensured_src(log, :throw).each_slice(1) { |x| throw :stop, x } }]
log << [:first, make_ensured_src(log, :first).each_slice(1).first(1)]
out_ex = []
make_ensured_src(log, :exhaust).each_slice(2) { |x| out_ex << x }
log << [:exhaust, out_ex]
p log

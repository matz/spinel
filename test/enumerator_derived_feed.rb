# Derived enumerators (with_index, chained with_index, each_slice, each_cons,
# cycle) must forward fed values through direct pulls to their source generator.

def make_gen
  Enumerator.new do |y|
    a = y.yield(:a)
    b = y.yield([:got_a, a])
    y.yield([:got_b, b])
  end
end

# 1. Single with_index
e1 = make_gen.with_index
p [:wi1, e1.next_values]
e1.feed("reply_" + "one")
p [:wi2, e1.next_values]
e1.feed([:r2, 42])
p [:wi3, e1.next_values]

# 2. Chained with_index(offset).with_index(offset)
e2 = make_gen.with_index(10).with_index(100)
p [:wi_chain1, e2.next_values]
e2.feed(:c1)
p [:wi_chain2, e2.next_values]
e2.feed(:c2)
p [:wi_chain3, e2.next_values]

# 3. each_slice(2)
e3 = make_gen.each_slice(2)
p [:sl1, e3.next_values]
e3.feed(:s1)
p [:sl2, e3.next_values]

# 4. each_cons(2)
e4 = make_gen.each_cons(2)
p [:co1, e4.next_values]
e4.feed(:k1)
p [:co2, e4.next_values]

# 5. cycle (first pass receives fed values, subsequent passes replay cached items)
e5 = make_gen.cycle
p [:cy1, e5.next_values]
e5.feed(:cy_r1)
p [:cy2, e5.next_values]
e5.feed(:cy_r2)
p [:cy3, e5.next_values]
p [:cy4, e5.next_values]
p [:cy5, e5.next_values]

# 6. Materialized enumerator: next returning a peeked item preserves pending feed
e6 = [1, 2, 3].each_cons(1)
p [:pk1_n1, e6.next]
p [:pk1_p, e6.peek]
e6.feed(:a)
p [:pk1_n2, e6.next]
p [:pk1_f2, (begin; e6.feed(:b); :ok; rescue TypeError; :type_error; end)]
p [:pk1_n3, e6.next]
p [:pk1_f3, (begin; e6.feed(:c); :ok; rescue TypeError; :type_error; end)]

# 7. Materialized enumerator: peek after next consumes pending feed; peek before first next preserves it
e7 = [1, 2, 3].each_cons(1)
p [:pk2_n1, e7.next]
e7.feed(:a)
p [:pk2_p, e7.peek]
p [:pk2_f2, (begin; e7.feed(:b); :ok; rescue TypeError; :type_error; end)]

e8 = [1, 2, 3].each_cons(1)
e8.feed(:a)
p [:pk3_p, e8.peek]
p [:pk3_f2, (begin; e8.feed(:b); :ok; rescue TypeError; :type_error; end)]

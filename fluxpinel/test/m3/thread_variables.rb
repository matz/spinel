# Thread#thread_variable_get / _set / ? / thread_variables and Thread#fetch:
# separate namespace from Thread#[] / []=, nil-valued thread variables stay
# listed in thread_variables, exact arity errors, and FrozenError on freeze.

t = Thread.new do
  cur = Thread.current
  p [:init, cur.thread_variable_get(:role), cur.thread_variable?(:role)]
  p [:set_sym, cur.thread_variable_set(:role, "worker")]
  p [:get_sym, cur.thread_variable_get(:role), cur.thread_variable_get("role")]
  p [:pred, cur.thread_variable?(:role), cur.thread_variable?("role")]
  p [:vars, cur.thread_variables.include?(:role), cur.keys.include?(:role)]

  # Separate namespace from indexed locals ([] / []= / keys / fetch).
  cur[:role] = "fiber_val"
  p [:separate, cur[:role], cur.thread_variable_get(:role), cur.keys, cur.thread_variables]

  p [:set_str, cur.thread_variable_set("slot", 7)]
  p [:get_str, cur.thread_variable_get(:slot), cur.thread_variable?("slot")]

  # Setting a thread variable to nil clears its value and predicate, but retains the name.
  p [:tv_nil, cur.thread_variable_set(:role, nil), cur.thread_variable?(:role), cur.thread_variable_get(:role)]
  p [:tv_nil_listed, cur.thread_variables.include?(:role), cur[:role]]
  cur.thread_variable_set(:fresh_nil, nil)
  p [:fresh_nil, cur.thread_variable_get(:fresh_nil), cur.thread_variable?(:fresh_nil), cur.thread_variables.include?(:fresh_nil)]

  # Setting an indexed local to nil removes it from keys.
  cur[:role] = nil
  p [:idx_nil, cur[:role], cur.key?(:role), cur.keys]

  cur[:k] = "v"
  p [:fetch_hit, cur.fetch(:k), cur.fetch("k")]
  p [:fetch_def, cur.fetch(:missing, :fallback)]
  p [:fetch_blk, cur.fetch(:missing) { |k| "blk:#{k}" }]

  begin
    cur.fetch(:missing)
  rescue KeyError => e
    p [:fetch_err, e.class, e.key, e.receiver.equal?(cur)]
  end

  begin
    cur.thread_variable_get(123)
  rescue TypeError => e
    p [:type_err, e.class]
  end

  [
    [:arity_get, -> { cur.thread_variable_get }],
    [:arity_set, -> { cur.thread_variable_set(:a) }],
    [:arity_fetch, -> { cur.fetch }],
  ].each do |label, fn|
    begin
      fn.call
    rescue ArgumentError => e
      p [label, e.message]
    end
  end
end
t.join

# Set from another thread (the pattern used to tag worker threads) and freeze.
u = Thread.new { sleep(0.05) }
u.thread_variable_set(:tag, "reader")
p [:cross_thread, u.thread_variable_get(:tag), u.thread_variable?(:tag)]
u.join
u.freeze
begin
  u.thread_variable_set(:tag, "changed")
rescue FrozenError => e
  p [:frozen_tv, e.class]
end
begin
  u[:tag] = "changed"
rescue FrozenError => e
  p [:frozen_idx, e.class]
end
p [:after_freeze, u.thread_variable_get(:tag)]

main = Thread.current
main.thread_variable_set(:retained, ["main", "thread"])
GC.start
p [:main_vars, main.thread_variable_get(:retained), main.thread_variables.include?(:retained)]

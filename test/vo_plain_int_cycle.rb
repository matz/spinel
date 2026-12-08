# Regression coverage for int_value_plain across mutually recursive integer
# locals where one write can produce nil, plus case/unless/begin joins.

def cycle_nullable_a_first(arr, steps)
  a = 1
  b = 2
  i = 0
  while i < steps
    a = arr[i]
    a = b if false
    b = a
    i += 1
  end
  # Query both a and b directly via interpolation/to_s (calls int_value_plain)
  "a=#{a}|b=#{b}|bs=#{b.to_s}"
end

def cycle_nullable_b_first(arr, steps)
  a = 1
  b = 2
  i = 0
  while i < steps
    a = b if false
    a = arr[i]
    b = a
    i += 1
  end
  "a=#{a}|b=#{b}|bs=#{b.to_s}"
end

def plain_joins(flag, k)
  x = unless flag
    10
  else
    case k
    when 0 then 20
    when 1 then 30
    else
      begin
        40
      rescue
        50
      end
    end
  end
  "#{x}:#{x.to_s}"
end

p cycle_nullable_a_first([10, 20], 0)
p cycle_nullable_a_first([10, 20], 1)
p cycle_nullable_a_first([10, 20], 2)
p cycle_nullable_a_first([10, 20], 3)
p cycle_nullable_b_first([10, 20], 2)
p cycle_nullable_b_first([10, 20], 3)
p plain_joins(false, 0)
p plain_joins(true, 0)
p plain_joins(true, 1)
p plain_joins(true, 2)

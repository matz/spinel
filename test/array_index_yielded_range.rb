nums = [10, 20, 30, 40]
[1, 0..1, 2..].each { |i| p nums[i] }

indices = [0, ..1, 2...4]
indices.each { |index| p nums[index] }

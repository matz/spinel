h = {1=>7}
p h.fetch_values(1) { |k: [puts("default")]| k }
p h.fetch_values(2) { |k: [puts("default")]| k }

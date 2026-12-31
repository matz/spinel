module Binary
  ffi_callback :part, [:int], :binstr
  ffi_source <<~C
    typedef const char *(*part_fn)(int);
    int probe(part_fn part) {
      const char *s = part(0);
      if (!s || sp_ffi_bin_len != 3 || s[1] != 0 || s[2] != 'b') return 1;
      if (part(1) || sp_ffi_bin_len != 0) return 2;
      if (!part(2) || sp_ffi_bin_len != 2) return 3;
      return 0;
    }
  C
  ffi_func :probe, [:part], :int
end

def part(i)
  ["a\0b".b, nil, "é"][i]
end

p Binary.probe(method(:part))

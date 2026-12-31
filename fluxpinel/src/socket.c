/* socket.c -- the socket classes of the runtime: TCPServer, TCPSocket,
   UNIXServer, UNIXSocket, UDPSocket and Socket, and Addrinfo.

   A socket is an sp_File whose mode labels the kind (sp_io_fdopen_sock),
   so the IO methods of global.c read and write it as they do a file. This
   file adds what codegen writes into the typed program by hand (the
   constructors in codegen_call.c, the methods of a socket in
   codegen_call_io.c, the constants in codegen_call_class.c): the same
   runtime calls, from a boxed receiver. A wait of the runtime (accept)
   gives the walker lock up for its time, as a read does. */

#include <netdb.h>

#define FX_IS(s) (!strcmp(name, (s)))

/* The kind of sp_sock_for_fd for a class name: 0 for Socket. */
static int fx_sock_kind(const char *cls) {
  if (!strcmp(cls, "TCPServer")) return 1;
  if (!strcmp(cls, "TCPSocket")) return 2;
  if (!strcmp(cls, "UDPSocket")) return 3;
  if (!strcmp(cls, "UNIXServer")) return 4;
  if (!strcmp(cls, "UNIXSocket")) return 5;
  return 0;
}

static int fx_is_sock_class(const char *cls) {
  return fx_sock_kind(cls) || !strcmp(cls, "Socket") || !strcmp(cls, "BasicSocket") || !strcmp(cls, "IPSocket");
}

/* A packed sockaddr that the runtime answers: a binary String, as CRuby's */
static sp_RbVal fx_sockaddr_box(const char *sa) { return sp_box_str_new(sp_str_as_binary(sa)); }

/* A packed sockaddr argument (Socket.sockaddr_in, Addrinfo#to_sockaddr): a
   byte String, which may hold NUL */
static const char *fx_sockaddr_arg(sp_RbVal v, sp_int *len) {
  const char *sa = sp_poly_arg_str_chk(v);
  *len = (sp_int)sp_str_byte_len(sa);
  return sa;
}

/* Addrinfo.tcp(host, port), .udp(host, port), .ip(host) and .unix(path):
   an sp_Addrinfo of the runtime, as codegen_call_module.c makes them */
static int fx_addrinfo_class(const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  sp_Addrinfo *a;
  if ((FX_IS("tcp") || FX_IS("udp")) && argc == 2) {
    const char *host = sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(host);
    a = sp_addrinfo_new(host, sp_poly_arg_int_chk(argv[1]), sp_sock_const(FX_IS("udp") ? "SOCK_DGRAM" : "SOCK_STREAM"), 0);
  } else if (FX_IS("ip") && argc == 1) {
    a = sp_addrinfo_new(sp_poly_arg_str_chk(argv[0]), 0, 0, 0);
  } else if (FX_IS("unix") && argc == 1) {
    a = sp_addrinfo_new(sp_poly_arg_str_chk(argv[0]), 0, sp_sock_const("SOCK_STREAM"), 1);
  } else if (FX_IS("getaddrinfo") && argc >= 2) {
    /* The runtime resolver has no deadline. */
    if (fx_is_kwargs(argv[argc - 1])) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[--argc]);
      for (sp_int i = 0; i < SP_HLEN(h); i++) {
        sp_RbVal key = h->keys[h->order[i]];
        if (key.tag != SP_TAG_SYM || strcmp(sp_sym_to_s((sp_sym)key.v.i), "timeout"))
          sp_raise_cls("ArgumentError", sp_sprintf("unknown keyword: %s", sp_poly_inspect(key)));
        if (h->vals[h->order[i]].tag != SP_TAG_NIL) fx_gap("Addrinfo.getaddrinfo with a timeout");
      }
    }
    if (argc < 2 || argc > 6) fx_arity_error(argc, 2, 4, 0);
    const char *host = argv[0].tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(host);
    sp_RbVal hint[4];
    for (int i = 0; i < 4; i++) hint[i] = i + 2 < argc ? argv[i + 2] : sp_box_nil();
    /* a service name is looked up for the socket type asked for; the lookup can wait */
    sp_int st = hint[1].tag == SP_TAG_NIL ? 0 : sp_sock_addrinfo_hint(hint[1], 0);
    sp_int port = 0;
    if (argv[1].tag != SP_TAG_NIL) FX_UNLOCKED(port = sp_sock_port_arg_st(argv[1], st));
    sp_PolyArray *list;
    FX_UNLOCKED_ROOT(list = sp_addrinfo_getaddrinfo(host, port, argv[1], hint[0], hint[1], hint[2], hint[3]), SP_GC_ROOT(list));
    *out = sp_box_poly_array(list);
    return 1;
  } else if (FX_IS("new") && argc >= 1 && argc <= 4) {
    /* Addrinfo.new(sockaddr[, family[, socktype[, protocol]]]): a packed sockaddr or an address array */
    sp_RbVal v[4];
    for (int i = 0; i < 4; i++) v[i] = i < argc ? argv[i] : sp_box_nil();
    FX_UNLOCKED_ROOT(a = sp_addrinfo_from(v[0], v[1], v[2], v[3]), SP_GC_ROOT(a));
  } else {
    return 0;
  }
  *out = sp_box_addrinfo(a);
  return 1;
}

/* The class methods: new and open of each class, for_fd, and the class
   methods of Socket. */
static int fx_sock_class(const FxClass *k, const char *name, int argc, sp_RbVal *argv, const FxBlock *blk,
                         sp_RbVal *out) {
  if (k->cls_id >= 0) return 0;
  if (blk && (strcmp(k->name, "Socket") || !(FX_IS("tcp") || FX_IS("unix")))) return 0;
  if (!strcmp(k->name, "Addrinfo")) return fx_addrinfo_class(name, argc, argv, out);
  if (!fx_is_sock_class(k->name)) return 0;
  const char *cn = k->name;
  int is_new = FX_IS("new") || FX_IS("open");
  sp_File *f = NULL;
  /* Socket.pair(domain, type[, protocol]) and UNIXSocket.pair([type[,
     protocol]]): the two ends, as the runtime makes them */
  int is_unix = !strcmp(cn, "UNIXSocket");
  if ((FX_IS("pair") || FX_IS("socketpair")) &&
      (is_unix ? argc <= 2 : !strcmp(cn, "Socket") && argc >= 2 && argc <= 3)) {
    sp_int dom = is_unix ? sp_sock_const("AF_UNIX") : sp_sock_family_arg(argv[0], 1);
    sp_int type = is_unix ? (argc >= 1 ? sp_sock_family_arg(argv[0], 0) : sp_sock_const("SOCK_STREAM"))
                          : sp_sock_family_arg(argv[1], 0);
    sp_int proto = argc == (is_unix ? 2 : 3) ? sp_poly_arg_int_chk(argv[argc - 1]) : 0;
    int fds[2];
    sp_sock_socketpair(dom, type, proto, fds);
    sp_File *a = sp_sock_pair_handle(fds, 0, is_unix);
    SP_GC_ROOT(a);
    sp_File *b = sp_sock_pair_handle(fds, 1, is_unix);
    SP_GC_ROOT(b);
    sp_PolyArray *pa = sp_PolyArray_new();
    SP_GC_ROOT(pa);
    sp_PolyArray_push(pa, sp_box_obj(a, SP_BUILTIN_IO));
    sp_PolyArray_push(pa, sp_box_obj(b, SP_BUILTIN_IO));
    *out = sp_box_poly_array(pa);
    return 1;
  }
  /* Socket classes share the runtime default. New sockets copy the
     setting and existing sockets keep their own. */
  if (FX_IS("do_not_reverse_lookup") && argc == 0) {
    *out = sp_box_bool(sp_sock_dnrl_default);
    return 1;
  }
  if (FX_IS("do_not_reverse_lookup=") && argc == 1) {
    sp_sock_dnrl_default = sp_poly_truthy(argv[0]);
    *out = argv[0];
    return 1;
  }
  /* IPSocket.getaddress(host), on IPSocket and the classes below it: the
     first address of the name; the lookup can wait */
  if (FX_IS("getaddress") && argc == 1 && (!strcmp(cn, "IPSocket") || !strcmp(cn, "TCPSocket") || !strcmp(cn, "UDPSocket"))) {
    const char *host = sp_poly_arg_str_chk(argv[0]), *s;
    SP_GC_ROOT_STR(host);
    FX_UNLOCKED_ROOT(s = sp_sock_getaddress(host), SP_GC_ROOT_STR(s));
    *out = sp_box_str_new(s);
    return 1;
  }
  if (!strcmp(cn, "Socket")) {
    if (FX_IS("ip_address_list") && argc == 0) {
      *out = sp_box_poly_array(sp_sock_ip_address_list());
      return 1;
    }
    /* Socket.getaddrinfo(host, port[, family[, socktype]]): the family and
       the socket type as an Integer, a String or a Symbol, or nil for any */
    if (FX_IS("getaddrinfo") && argc >= 2 && argc <= 7) {
      const char *host = argv[0].tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(argv[0]);
      SP_GC_ROOT_STR(host);
      sp_int port = argv[1].tag == SP_TAG_NIL ? 0 : sp_poly_arg_int_chk(argv[1]);
      sp_int fam = argc > 2 && argv[2].tag != SP_TAG_NIL ? sp_sock_addrinfo_hint(argv[2], 1) : 0;
      sp_int st = argc > 3 && argv[3].tag != SP_TAG_NIL ? sp_sock_addrinfo_hint(argv[3], 0) : 0;
      sp_PolyArray *a;
      /* AI_PASSIVE with no host: the wildcard addresses, not the loopback ones */
      sp_int flags = argc > 5 && argv[5].tag != SP_TAG_NIL ? sp_poly_arg_int_chk(argv[5]) : 0;
      /* CRuby takes an Integer or nil for the protocol */
      if (argc > 4 && argv[4].tag != SP_TAG_NIL) (void)sp_poly_arg_int_chk(argv[4]);
      int rl = argc > 6 ? sp_sock_rl_flag(argv[6]) : -1;
      /* the platform may refuse a canonical name of no host */
      if (!host && (flags & sp_sock_const("AI_CANONNAME"))) {
        struct addrinfo hints = { .ai_family = (int)fam, .ai_socktype = (int)st, .ai_flags = (int)flags };
        struct addrinfo *res = NULL;
        char service[24];
        snprintf(service, sizeof service, "%lld", (long long)port);
        int rc = getaddrinfo(NULL, service, &hints, &res);
        if (rc != 0) sp_raise_resolution_error(rc, sp_sprintf("getaddrinfo: %s", gai_strerror(rc)));
        freeaddrinfo(res);
      }
      if (!host && (flags & sp_sock_const("AI_PASSIVE"))) {
        sp_int v6 = sp_sock_const("AF_INET6");
        FX_UNLOCKED_ROOT(a = sp_sock_getaddrinfo(fam == v6 ? "::" : "0.0.0.0", port, fam, st, 0, 0, rl), SP_GC_ROOT(a));
        if (fam == 0) {
          SP_GC_ROOT(a);
          sp_PolyArray *b;
          FX_UNLOCKED_ROOT(b = sp_sock_getaddrinfo("::", port, v6, st, 0, 0, rl), SP_GC_ROOT(b));
          SP_GC_ROOT(b);
          for (sp_int i = 0; i < b->len; i++) sp_PolyArray_push(a, sp_PolyArray_get(b, i));
        }
      } else {
        FX_UNLOCKED_ROOT(a = sp_sock_getaddrinfo(host, port, fam, st, 0, 0, rl), SP_GC_ROOT(a));
      }
      *out = sp_box_poly_array(a);
      return 1;
    }
    if ((FX_IS("sockaddr_in") || FX_IS("pack_sockaddr_in")) && argc == 2) {
      const char *host = sp_poly_arg_str_chk(argv[1]);
      SP_GC_ROOT_STR(host);
      sp_int port = sp_poly_arg_int_chk(argv[0]);
      const char *sa;
      /* the lookup of a host name can wait */
      FX_UNLOCKED_ROOT(sa = sp_sock_pack_sockaddr_in(port, host), SP_GC_ROOT_STR(sa));
      *out = fx_sockaddr_box(sa);
      return 1;
    }
    if ((FX_IS("sockaddr_un") || FX_IS("pack_sockaddr_un")) && argc == 1) {
      *out = fx_sockaddr_box(sp_sock_pack_sockaddr_un(sp_poly_arg_str_chk(argv[0])));
      return 1;
    }
    if (FX_IS("unpack_sockaddr_in") && argc == 1) {
      *out = sp_box_poly_array(sp_sock_unpack_sockaddr_in(sp_poly_arg_str_chk(argv[0])));
      return 1;
    }
    if (FX_IS("unpack_sockaddr_un") && argc == 1) {
      *out = sp_box_str_new(sp_sock_unpack_sockaddr_un(sp_poly_arg_str_chk(argv[0])));
      return 1;
    }
  }
  if (FX_IS("for_fd") && argc == 1) {
    f = sp_sock_for_fd(sp_poly_arg_int_chk(argv[0]), fx_sock_kind(cn));
  } else if (is_new && !strcmp(cn, "TCPServer") && argc >= 1 && argc <= 2) {
    /* TCPServer.new(port) and TCPServer.new(host, port); a nil host binds
       every address */
    const char *host = argc == 2 && argv[0].tag != SP_TAG_NIL ? sp_poly_arg_str_chk(argv[0]) : NULL;
    sp_int port = sp_poly_arg_int_chk(argv[argc - 1]);
    /* the runtime's maker, as the code spinel emits calls it: a bind or a
       connect that fails raises its Errno with the address in the message
       (Errno::ECONNREFUSED "Connection refused - connect(2) for ..."), and
       an unresolved host its SocketError */
    FX_UNLOCKED_ROOT(f = sp_sock_tcp_server(host, port), SP_GC_ROOT(f));
  } else if (is_new && !strcmp(cn, "TCPSocket") &&
             (argc == 2 || (argc == 3 && fx_is_kwhash(argv[2])))) {
    const char *host = sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(host);
    sp_int port = sp_poly_arg_int_chk(argv[1]);
    if (argc == 3) {
      sp_PolyPolyHash *h = sp_poly_as_poly_poly_hash(argv[2]);
      sp_RbVal tv = sp_PolyPolyHash_get(h, sp_box_sym(sp_sym_intern("connect_timeout")));
      sp_float secs = tv.tag == SP_TAG_NIL ? -SP_FLT(1.0) : fx_time_interval(tv, 0);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      FX_UNLOCKED_ROOT(f = sp_sock_tcp_connect_from(host, port, sp_box_nil(), sp_box_nil(),
                                                    secs < 0 ? sp_box_nil() : sp_box_float(secs)), SP_GC_ROOT(f));
    } else {
      FX_UNLOCKED_ROOT(f = sp_sock_tcp_client(host, port), SP_GC_ROOT(f));
    }
  } else if (is_new && !strcmp(cn, "UNIXServer") && argc == 1) {
    f = sp_sock_unix_server(sp_poly_arg_str_chk(argv[0]));
  } else if (is_new && !strcmp(cn, "UNIXSocket") && argc == 1) {
    FX_UNLOCKED_ROOT(f = sp_sock_unix_connect(sp_poly_arg_str_chk(argv[0])), SP_GC_ROOT(f));
  } else if (is_new && !strcmp(cn, "UDPSocket") && argc <= 1) {
    f = sp_sock_udp_new(argc == 1 ? sp_sock_family_arg(argv[0], 1) : sp_sock_const("AF_INET"));
  } else if (is_new && !strcmp(cn, "Socket") && argc >= 2 && argc <= 3) {
    f = sp_sock_new(sp_sock_family_arg(argv[0], 1), sp_sock_family_arg(argv[1], 0),
                    argc == 3 ? sp_poly_arg_int_chk(argv[2]) : 0);
  } else if (!strcmp(cn, "Socket") && FX_IS("tcp") && (argc == 2 || (argc == 3 && fx_is_kwhash(argv[2])))) {
    const char *host = sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(host);
    sp_int port = sp_poly_arg_int_chk(argv[1]);
    sp_RbVal tv = sp_box_nil();
    if (argc == 3) {
      static const char *const keys[] = { "connect_timeout", NULL };
      if (!fx_kwargs_only(argv[2], keys)) fx_gap("Socket.tcp with keywords other than connect_timeout");
      tv = sp_PolyPolyHash_get(sp_poly_as_poly_poly_hash(argv[2]), sp_box_sym(sp_sym_intern("connect_timeout")));
    }
    if (tv.tag == SP_TAG_NIL) {
      FX_UNLOCKED_ROOT(f = sp_sock_tcp_socket(host, port), SP_GC_ROOT(f));
    } else {
      sp_float secs = fx_time_interval(tv, 0);
      if (L.ctl != FX_CTL_NONE) { *out = sp_box_nil(); return 1; }
      FX_UNLOCKED_ROOT(f = sp_sock_tcp_connect_timeout(host, port, secs), SP_GC_ROOT(f));
      f->mode = SPL("socket");   /* Socket.tcp returns a Socket, as in sp_sock_tcp_socket */
    }
  } else if (!strcmp(cn, "Socket") && FX_IS("unix") && argc == 1) {
    FX_UNLOCKED_ROOT(f = sp_sock_unix_socket(sp_poly_arg_str_chk(argv[0])), SP_GC_ROOT(f));
  } else if (!strcmp(cn, "Socket") && FX_IS("gethostname") && argc == 0) {
    *out = sp_box_str_new(sp_sock_gethostname());
    return 1;
  } else if (!strcmp(cn, "Socket") && FX_IS("tcp_server_sockets") && argc == 2) {
    const char *host = argv[0].tag == SP_TAG_NIL ? NULL : sp_poly_arg_str_chk(argv[0]);
    sp_int port = sp_poly_arg_int_chk(argv[1]);
    sp_PolyArray *a;
    FX_UNLOCKED_ROOT(a = sp_sock_tcp_server_sockets(host, port), SP_GC_ROOT(a));
    *out = sp_box_poly_array(a);
    return 1;
  } else {
    return 0;
  }
  *out = blk ? fx_file_with(f, blk) : sp_box_obj(f, SP_BUILTIN_IO);
  return 1;
}

/* The methods of a socket handle, from fx_io_core. */
static int fx_sock_core(sp_File *f, const char *name, int argc, sp_RbVal *argv, sp_RbVal *out) {
  int kw = argc > 0 && fx_is_kwargs(argv[argc - 1]);
  /* (a Socket's accept answers [Socket, Addrinfo]: sp_sock_accept_answer) */
  if (FX_IS("accept") && argc == 0) {
    sp_File *c;
    FX_UNLOCKED_ROOT(c = sp_sock_accept(f), SP_GC_ROOT(c));
    *out = sp_sock_accept_answer(f, c);
    return 1;
  }
  /* accept_nonblock(exception: false) answers :wait_readable when no
     connection waits, as codegen emits it */
  if (FX_IS("accept_nonblock") && argc == kw) {
    int exc = kw ? fx_kw_exception(argv[0]) : 1;
    sp_File *c = sp_sock_accept_nb(f, exc);
    *out = c ? sp_sock_accept_answer(f, c) : sp_box_sym(sp_sym_intern("wait_readable"));
    return 1;
  }
  if ((FX_IS("addr") || FX_IS("peeraddr")) && argc <= 1 && !kw) {
    /* the lookup of the host name can wait */
    int peer = FX_IS("peeraddr"), rl = argc == 1 ? sp_sock_rl_flag(argv[0]) : -1;
    sp_PolyArray *a;
    FX_UNLOCKED_ROOT(a = sp_sock_addr_rl(f, peer, rl), SP_GC_ROOT(a));
    *out = sp_box_poly_array(a);
    return 1;
  }
  if (FX_IS("listen") && argc == 1) {
    *out = sp_box_int(sp_sock_listen(f, sp_poly_arg_int_chk(argv[0])));
    return 1;
  }
  /* bind and connect take a host and a port, or the address packed
     (Socket.sockaddr_in, Addrinfo#to_sockaddr); a connect can wait */
  if ((FX_IS("bind") || FX_IS("connect")) && (argc == 1 || argc == 2) && !kw) {
    int is_bind = FX_IS("bind");
    sp_int n;
    if (argc == 2) {
      const char *host = sp_poly_arg_str_chk(argv[0]);
      SP_GC_ROOT_STR(host);
      sp_int port = sp_poly_arg_int_chk(argv[1]);
      if (is_bind) FX_UNLOCKED(n = sp_sock_bind(f, host, port));
      else FX_UNLOCKED(n = sp_sock_connect(f, host, port));
    } else {
      sp_int len;
      const char *sa = fx_sockaddr_arg(argv[0], &len);
      SP_GC_ROOT_STR(sa);
      if (is_bind) n = sp_sock_bind_sa(f, sa, len);
      else FX_UNLOCKED(n = sp_sock_connect_sa(f, sa, len));
    }
    *out = sp_box_int(n);
    return 1;
  }
  /* connect_nonblock(sockaddr[, exception: false]) answers :wait_writable
     while the connection is in progress, as codegen emits it */
  if (FX_IS("connect_nonblock") && argc == 1 + kw) {
    int exc = kw ? fx_kw_exception(argv[1]) : 1;
    sp_int len;
    const char *sa = fx_sockaddr_arg(argv[0], &len);
    SP_GC_ROOT_STR(sa);
    sp_oint n = sp_sock_connect_nb_sa(f, sa, len, exc);
    *out = n.nil ? sp_box_sym(sp_sym_intern("wait_writable")) : sp_box_int(n.v);
    return 1;
  }
  if (FX_IS("getsockopt") && argc == 2) {
    *out = sp_box_sockopt(sp_sock_getsockopt(f, sp_poly_arg_int_chk(argv[0]), sp_poly_arg_int_chk(argv[1])));
    return 1;
  }
  if ((FX_IS("local_address") || FX_IS("remote_address")) && argc == 0) {
    *out = sp_box_addrinfo(sp_sock_address(f, FX_IS("remote_address")));
    return 1;
  }
  if ((FX_IS("getsockname") || FX_IS("getpeername")) && argc == 0) {
    *out = fx_sockaddr_box(sp_sock_getname(f, FX_IS("getpeername")));
    return 1;
  }
  if (FX_IS("setsockopt") && argc == 1) {   /* a Socket::Option */
    *out = sp_box_int(sp_sock_setsockopt_option(f, argv[0]));
    return 1;
  }
  if (FX_IS("setsockopt") && argc == 3) {
    *out = sp_box_int(sp_sock_setsockopt_poly(f, sp_poly_arg_int_chk(argv[0]), sp_poly_arg_int_chk(argv[1]), argv[2]));
    return 1;
  }
  if (FX_IS("shutdown") && argc <= 1) {
    *out = sp_box_int(sp_sock_shutdown(f, argc == 1 ? sp_poly_arg_int_chk(argv[0]) : 2));
    return 1;
  }
  if ((FX_IS("recv") || FX_IS("recvfrom")) && (argc == 1 || argc == 2)) {
    sp_int len = sp_poly_arg_int_chk(argv[0]), flags = argc == 2 ? sp_poly_arg_int_chk(argv[1]) : 0;
    if (FX_IS("recvfrom")) {
      sp_PolyArray *pair;
      FX_UNLOCKED_ROOT(pair = sp_sock_recvfrom_flags(f, len, flags), SP_GC_ROOT(pair));
      *out = sp_box_poly_array(pair);
    } else {
      const char *s;
      FX_UNLOCKED_ROOT(s = sp_sock_recv_flags(f, len, flags), SP_GC_ROOT_STR(s));
      *out = sp_box_str_new(s);
    }
    return 1;
  }
  /* send(msg, flags) and send(msg, flags, host, port): the bytes sent;
     ahead of Object#send, which would read the message as a method name */
  if (FX_IS("send") && (argc == 2 || argc == 4)) {
    const char *msg = sp_poly_arg_str_chk(argv[0]);
    SP_GC_ROOT_STR(msg);
    sp_int flags = sp_poly_arg_int_chk(argv[1]);
    const char *host = argc == 4 ? sp_poly_arg_str_chk(argv[2]) : NULL;
    SP_GC_ROOT_STR(host);
    sp_int port = argc == 4 ? sp_poly_arg_int_chk(argv[3]) : 0, n;
    if (argc == 4) FX_UNLOCKED(n = sp_sock_send_to(f, msg, (sp_int)sp_str_byte_len(msg), flags, host, port));
    else FX_UNLOCKED(n = sp_sock_send(f, msg, (sp_int)sp_str_byte_len(msg), flags));
    *out = sp_box_int(n);
    return 1;
  }
  if (FX_IS("do_not_reverse_lookup") && argc == 0) {
    *out = sp_box_bool(sp_sock_dnrl(f));
    return 1;
  }
  if (FX_IS("do_not_reverse_lookup=") && argc == 1) {
    sp_sock_set_dnrl(f, sp_poly_truthy(argv[0]));
    *out = argv[0];
    return 1;
  }
  return 0;
}

/* An Addrinfo and a Socket::Option: inspect and to_s before the generic
   inspect of fx_core, and the level of an option, which the generated
   table leaves out */
static int fx_addrinfo_core(sp_RbVal r, const char *name, int argc, sp_RbVal *out) {
  if (r.tag != SP_TAG_OBJ || !r.v.p || argc != 0) return 0;
  if (r.cls_id == SP_BUILTIN_ADDRINFO && FX_IS("inspect")) {
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_addrinfo_inspect((sp_Addrinfo *)r.v.p), SP_GC_ROOT_STR(s));
    *out = sp_box_str_new(s);
    return 1;
  }
  /* Addrinfo#to_sockaddr, and to_s, which is the same in CRuby: a binary
     String (the generated row answers it as text) */
  if (r.cls_id == SP_BUILTIN_ADDRINFO && (FX_IS("to_sockaddr") || FX_IS("to_s"))) {
    const char *s;
    FX_UNLOCKED_ROOT(s = sp_addrinfo_to_sockaddr((sp_Addrinfo *)r.v.p), SP_GC_ROOT_STR(s));
    *out = fx_sockaddr_box(s);
    return 1;
  }
  if (r.cls_id != SP_BUILTIN_SOCKOPT) return 0;
  sp_SockOpt *o = (sp_SockOpt *)r.v.p;
  if (FX_IS("inspect") || FX_IS("to_s")) { *out = sp_box_str_new(sp_sockopt_inspect(o)); return 1; }
  if (FX_IS("level")) { *out = sp_box_int(o->level); return 1; }
  return 0;
}

/* The constants of Socket are the system's: the names and values of the
   runtime's table, which holds those that this platform defines. */
static void fx_sock_init(void) {
  FxClass *sock = fx_builtin("Socket");
  sp_int v;
  const char *name;
  for (size_t i = 0; (name = sp_sock_const_at(i, &v)); i++) fx_const_set(sock, sp_sym_intern(name), sp_box_int(v));
}

#undef FX_IS

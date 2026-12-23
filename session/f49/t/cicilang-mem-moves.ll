; cicilang

%struct.pk = type <{ i8, [70 x i32] }>
%struct.holds = type { i8, %struct.pk, %struct.big }
%struct.anon.0 = type { i16, i16 }
%struct.big = type { [300 x i8], i32, [40 x double], [9 x %struct.anon.0], [4 x i8] }
@.str.0 = private unnamed_addr constant [12 x i8] c"zero %u %u\0A\00"
@.str.1 = private unnamed_addr constant [16 x i8] c"chain %u %u %u\0A\00"
@.str.2 = private unnamed_addr constant [17 x i8] c"array %u idx %d\0A\00"
@.str.3 = private unnamed_addr constant [9 x i8] c"self %u\0A\00"
@.str.4 = private unnamed_addr constant [31 x i8] c"member of an assignment %d %u\0A\00"
@.str.5 = private unnamed_addr constant [12 x i8] c"swap %u %u\0A\00"
@.str.6 = private unnamed_addr constant [22 x i8] c"by value %d %d %d %d\0A\00"
@.str.7 = private unnamed_addr constant [15 x i8] c"heap %d %d %u\0A\00"
@.str.8 = private unnamed_addr constant [17 x i8] c"packed %d %d %u\0A\00"
@.str.9 = private unnamed_addr constant [12 x i8] c"init %u %u\0A\00"
@.str.10 = private unnamed_addr constant [13 x i8] c"volatile %u\0A\00"
@.str.11 = private unnamed_addr constant [24 x i8] c"through pointers %d %d\0A\00"
@.str.12 = private unnamed_addr constant [18 x i8] c"literal %d %d %d\0A\00"
@idx = global i32 0

define internal i32 @sum(ptr %arg.p, i64 %arg.n) {
entry:
  %arg.p.addr = alloca ptr
  %arg.n.addr = alloca i64
  %b.1 = alloca ptr
  %h.3 = alloca i32
  %i.4 = alloca i64
  store ptr %arg.p, ptr %arg.p.addr
  store i64 %arg.n, ptr %arg.n.addr
  %t2 = load ptr, ptr %arg.p.addr
  store ptr %t2, ptr %b.1
  store i32 2166136261, ptr %h.3
  %t5 = sext i32 0 to i64
  store i64 %t5, ptr %i.4
  br label %L6
L6:
  %t10 = load i64, ptr %i.4
  %t11 = load i64, ptr %arg.n.addr
  %t12 = icmp ult i64 %t10, %t11
  br i1 %t12, label %L7, label %L9
L7:
  %t13 = load i32, ptr %h.3
  %t14 = load ptr, ptr %b.1
  %t15 = load i64, ptr %i.4
  %t16 = getelementptr inbounds i8, ptr %t14, i64 %t15
  %t17 = load i8, ptr %t16
  %t18 = zext i8 %t17 to i32
  %t19 = xor i32 %t13, %t18
  %t20 = mul i32 %t19, 16777619
  store i32 %t20, ptr %h.3
  br label %L8
L8:
  %t21 = load i64, ptr %i.4
  %t22 = add i64 %t21, 1
  store i64 %t22, ptr %i.4
  br label %L6
L9:
  %t23 = load i32, ptr %h.3
  ret i32 %t23
}

define internal void @fill(ptr %arg.b, i32 %arg.k) {
entry:
  %arg.b.addr = alloca ptr
  %arg.k.addr = alloca i32
  %i.3 = alloca i32
  %i.24 = alloca i32
  %i.44 = alloca i32
  store ptr %arg.b, ptr %arg.b.addr
  store i32 %arg.k, ptr %arg.k.addr
  %t1 = load ptr, ptr %arg.b.addr
  %t2 = call ptr @memset(ptr %t1, i32 0, i64 664)
  store i32 0, ptr %i.3
  br label %L4
L4:
  %t8 = load i32, ptr %i.3
  %t9 = icmp slt i32 %t8, 300
  br i1 %t9, label %L5, label %L7
L5:
  %t10 = load i32, ptr %i.3
  %t11 = load i32, ptr %arg.k.addr
  %t12 = mul nsw i32 %t10, %t11
  %t13 = trunc i32 %t12 to i8
  %t14 = load ptr, ptr %arg.b.addr
  %t15 = getelementptr inbounds %struct.big, ptr %t14, i32 0, i32 0
  %t16 = load i32, ptr %i.3
  %t17 = sext i32 %t16 to i64
  %t18 = getelementptr inbounds i8, ptr %t15, i64 %t17
  store i8 %t13, ptr %t18
  br label %L6
L6:
  %t19 = load i32, ptr %i.3
  %t20 = add nsw i32 %t19, 1
  store i32 %t20, ptr %i.3
  br label %L4
L7:
  %t21 = load i32, ptr %arg.k.addr
  %t22 = load ptr, ptr %arg.b.addr
  %t23 = getelementptr inbounds %struct.big, ptr %t22, i32 0, i32 1
  store i32 %t21, ptr %t23
  store i32 0, ptr %i.24
  br label %L25
L25:
  %t29 = load i32, ptr %i.24
  %t30 = icmp slt i32 %t29, 40
  br i1 %t30, label %L26, label %L28
L26:
  %t31 = load i32, ptr %i.24
  %t32 = sitofp i32 %t31 to double
  %t33 = fmul double %t32, 0x3FE0000000000000
  %t34 = load i32, ptr %arg.k.addr
  %t35 = sitofp i32 %t34 to double
  %t36 = fadd double %t33, %t35
  %t37 = load ptr, ptr %arg.b.addr
  %t38 = getelementptr inbounds %struct.big, ptr %t37, i32 0, i32 2
  %t39 = load i32, ptr %i.24
  %t40 = sext i32 %t39 to i64
  %t41 = getelementptr inbounds double, ptr %t38, i64 %t40
  store double %t36, ptr %t41
  br label %L27
L27:
  %t42 = load i32, ptr %i.24
  %t43 = add nsw i32 %t42, 1
  store i32 %t43, ptr %i.24
  br label %L25
L28:
  store i32 0, ptr %i.44
  br label %L45
L45:
  %t49 = load i32, ptr %i.44
  %t50 = icmp slt i32 %t49, 9
  br i1 %t50, label %L46, label %L48
L46:
  %t51 = load i32, ptr %i.44
  %t52 = load i32, ptr %arg.k.addr
  %t53 = add nsw i32 %t51, %t52
  %t54 = trunc i32 %t53 to i16
  %t55 = load ptr, ptr %arg.b.addr
  %t56 = getelementptr inbounds %struct.big, ptr %t55, i32 0, i32 3
  %t57 = load i32, ptr %i.44
  %t58 = sext i32 %t57 to i64
  %t59 = getelementptr inbounds %struct.anon.0, ptr %t56, i64 %t58
  %t60 = getelementptr inbounds %struct.anon.0, ptr %t59, i32 0, i32 0
  store i16 %t54, ptr %t60
  %t61 = load i32, ptr %i.44
  %t62 = load i32, ptr %arg.k.addr
  %t63 = sub nsw i32 %t61, %t62
  %t64 = trunc i32 %t63 to i16
  %t65 = load ptr, ptr %arg.b.addr
  %t66 = getelementptr inbounds %struct.big, ptr %t65, i32 0, i32 3
  %t67 = load i32, ptr %i.44
  %t68 = sext i32 %t67 to i64
  %t69 = getelementptr inbounds %struct.anon.0, ptr %t66, i64 %t68
  %t70 = getelementptr inbounds %struct.anon.0, ptr %t69, i32 0, i32 1
  store i16 %t64, ptr %t70
  br label %L47
L47:
  %t71 = load i32, ptr %i.44
  %t72 = add nsw i32 %t71, 1
  store i32 %t72, ptr %i.44
  br label %L45
L48:
  ret void
}

define internal void @twice(ptr sret(%struct.big) align 8 %agg.result, ptr byval(%struct.big) align 8 %arg.b) {
entry:
  %t1 = getelementptr inbounds %struct.big, ptr %arg.b, i32 0, i32 1
  %t2 = load i32, ptr %t1
  %t3 = mul nsw i32 %t2, 2
  store i32 %t3, ptr %t1
  %t4 = load %struct.big, ptr %arg.b
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %agg.result, ptr align 8 %arg.b, i64 664, i1 false)
  ret void
}

define internal i32 @first(ptr byval(%struct.big) align 8 %arg.b, i32 %arg.i) {
entry:
  %arg.i.addr = alloca i32
  store i32 %arg.i, ptr %arg.i.addr
  %t1 = getelementptr inbounds %struct.big, ptr %arg.b, i32 0, i32 0
  %t2 = load i32, ptr %arg.i.addr
  %t3 = sext i32 %t2 to i64
  %t4 = getelementptr inbounds i8, ptr %t1, i64 %t3
  %t5 = load i8, ptr %t4
  %t6 = getelementptr inbounds %struct.big, ptr %arg.b, i32 0, i32 1
  %t7 = load i32, ptr %t6
  %t8 = sext i8 %t5 to i32
  %t9 = add nsw i32 %t8, %t7
  ret i32 %t9
}

define internal void @pick(ptr sret(%struct.big) align 8 %agg.result, ptr %arg.t, i32 %arg.i) {
entry:
  %arg.t.addr = alloca ptr
  %arg.i.addr = alloca i32
  store ptr %arg.t, ptr %arg.t.addr
  store i32 %arg.i, ptr %arg.i.addr
  %t1 = load ptr, ptr %arg.t.addr
  %t2 = load i32, ptr %arg.i.addr
  %t3 = sext i32 %t2 to i64
  %t4 = getelementptr inbounds %struct.big, ptr %t1, i64 %t3
  %t5 = load %struct.big, ptr %t4
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %agg.result, ptr align 8 %t4, i64 664, i1 false)
  ret void
}

define internal i32 @next() {
entry:
  %t1 = load i32, ptr @idx
  %t2 = add nsw i32 %t1, 1
  store i32 %t2, ptr @idx
  ret i32 %t1
}

define i32 @main() {
entry:
  %a.1 = alloca %struct.big, align 8
  %b.2 = alloca %struct.big, align 8
  %c.3 = alloca %struct.big, align 8
  %t.4 = alloca [4 x %struct.big]
  %z.9 = alloca %struct.big, align 8
  %m.42 = alloca i32
  %t46 = alloca %struct.big, align 8
  %sw.52 = alloca %struct.big, align 8
  %u.59 = alloca %struct.big, align 8
  %t61 = alloca %struct.big, align 16
  %t67 = alloca %struct.big, align 16
  %t69 = alloca %struct.big, align 16
  %t71 = alloca %struct.big, align 8
  %h.75 = alloca ptr
  %t87 = alloca %struct.big, align 16
  %t88 = alloca %struct.big, align 16
  %t90 = alloca %struct.big, align 16
  %t92 = alloca %struct.big, align 16
  %w.133 = alloca %struct.holds, align 8
  %w2.145 = alloca %struct.holds, align 8
  %q.147 = alloca %struct.pk, align 1
  %init.167 = alloca %struct.big, align 8
  %text.176 = alloca [400 x i8]
  %vo.186 = alloca %struct.big, align 8
  %back.188 = alloca %struct.big, align 8
  %pa.192 = alloca ptr
  %pb.193 = alloca ptr
  %lit.206 = alloca %struct.big, align 8
  %t207 = alloca %struct.big, align 8
  %t210 = alloca %struct.big, align 8
  call void @llvm.memset.p0.i64(ptr align 8 %t.4, i8 0, i64 2656, i1 false)
  %t5 = getelementptr inbounds %struct.big, ptr %t.4, i64 0
  call void @llvm.memset.p0.i64(ptr align 8 %t5, i8 0, i64 664, i1 false)
  %t6 = getelementptr inbounds %struct.big, ptr %t5, i32 0, i32 0
  call void @llvm.memset.p0.i64(ptr align 1 %t6, i8 0, i64 300, i1 false)
  %t7 = getelementptr inbounds i8, ptr %t6, i64 0
  %t8 = trunc i32 0 to i8
  store i8 %t8, ptr %t7
  call void @fill(ptr %a.1, i32 3)
  call void @fill(ptr %b.2, i32 5)
  call void @llvm.memset.p0.i64(ptr align 8 %z.9, i8 0, i64 664, i1 false)
  %t10 = getelementptr inbounds %struct.big, ptr %z.9, i32 0, i32 0
  call void @llvm.memset.p0.i64(ptr align 1 %t10, i8 0, i64 300, i1 false)
  %t11 = getelementptr inbounds i8, ptr %t10, i64 0
  %t12 = trunc i32 0 to i8
  store i8 %t12, ptr %t11
  %t13 = call i32 @sum(ptr %z.9, i64 664)
  %t14 = call i32 @sum(ptr %t.4, i64 2656)
  %t15 = call i32 (ptr, ...) @printf(ptr @.str.0, i32 %t13, i32 %t14)
  %t16 = load %struct.big, ptr %a.1
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %b.2, ptr align 8 %a.1, i64 664, i1 false)
  store %struct.big %t16, ptr %c.3
  %t17 = call i32 @sum(ptr %a.1, i64 664)
  %t18 = call i32 @sum(ptr %b.2, i64 664)
  %t19 = call i32 @sum(ptr %c.3, i64 664)
  %t20 = call i32 (ptr, ...) @printf(ptr @.str.1, i32 %t17, i32 %t18, i32 %t19)
  call void @fill(ptr %b.2, i32 7)
  %t21 = load %struct.big, ptr %b.2
  %t22 = call i32 @next()
  %t23 = sext i32 %t22 to i64
  %t24 = getelementptr inbounds %struct.big, ptr %t.4, i64 %t23
  store %struct.big %t21, ptr %t24
  %t25 = load %struct.big, ptr %a.1
  %t26 = call i32 @next()
  %t27 = sext i32 %t26 to i64
  %t28 = getelementptr inbounds %struct.big, ptr %t.4, i64 %t27
  store %struct.big %t25, ptr %t28
  %t29 = sext i32 0 to i64
  %t30 = getelementptr inbounds %struct.big, ptr %t.4, i64 %t29
  %t31 = load %struct.big, ptr %t30
  %t32 = call i32 @next()
  %t33 = add nsw i32 %t32, 1
  %t34 = sext i32 %t33 to i64
  %t35 = getelementptr inbounds %struct.big, ptr %t.4, i64 %t34
  store %struct.big %t31, ptr %t35
  %t36 = call i32 @sum(ptr %t.4, i64 2656)
  %t37 = load i32, ptr @idx
  %t38 = call i32 (ptr, ...) @printf(ptr @.str.2, i32 %t36, i32 %t37)
  %t39 = load %struct.big, ptr %a.1
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %a.1, ptr align 8 %a.1, i64 664, i1 false)
  %t40 = call i32 @sum(ptr %a.1, i64 664)
  %t41 = call i32 (ptr, ...) @printf(ptr @.str.3, i32 %t40)
  %t43 = sext i32 1 to i64
  %t44 = getelementptr inbounds %struct.big, ptr %t.4, i64 %t43
  %t45 = load %struct.big, ptr %t44
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %c.3, ptr align 8 %t44, i64 664, i1 false)
  store %struct.big %t45, ptr %t46
  %t47 = getelementptr inbounds %struct.big, ptr %t46, i32 0, i32 1
  %t48 = load i32, ptr %t47
  store i32 %t48, ptr %m.42
  %t49 = load i32, ptr %m.42
  %t50 = call i32 @sum(ptr %c.3, i64 664)
  %t51 = call i32 (ptr, ...) @printf(ptr @.str.4, i32 %t49, i32 %t50)
  %t53 = load %struct.big, ptr %a.1
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %sw.52, ptr align 8 %a.1, i64 664, i1 false)
  %t54 = load %struct.big, ptr %b.2
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %a.1, ptr align 8 %b.2, i64 664, i1 false)
  %t55 = load %struct.big, ptr %sw.52
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %b.2, ptr align 8 %sw.52, i64 664, i1 false)
  %t56 = call i32 @sum(ptr %a.1, i64 664)
  %t57 = call i32 @sum(ptr %b.2, i64 664)
  %t58 = call i32 (ptr, ...) @printf(ptr @.str.5, i32 %t56, i32 %t57)
  %t60 = load %struct.big, ptr %a.1
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t61, ptr align 8 %a.1, i64 664, i1 false)
  call void @twice(ptr sret(%struct.big) align 8 %u.59, ptr byval(%struct.big) align 8 %t61)
  %t62 = getelementptr inbounds %struct.big, ptr %u.59, i32 0, i32 1
  %t63 = load i32, ptr %t62
  %t64 = getelementptr inbounds %struct.big, ptr %a.1, i32 0, i32 1
  %t65 = load i32, ptr %t64
  %t66 = load %struct.big, ptr %b.2
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t67, ptr align 8 %b.2, i64 664, i1 false)
  %t68 = call i32 @first(ptr byval(%struct.big) align 8 %t67, i32 9)
  call void @pick(ptr sret(%struct.big) align 8 %t69, ptr %t.4, i32 3)
  %t70 = load %struct.big, ptr %t69
  store %struct.big %t70, ptr %t71
  %t72 = getelementptr inbounds %struct.big, ptr %t71, i32 0, i32 1
  %t73 = load i32, ptr %t72
  %t74 = call i32 (ptr, ...) @printf(ptr @.str.6, i32 %t63, i32 %t65, i32 %t68, i32 %t73)
  %t76 = sext i32 3 to i64
  %t77 = mul i64 %t76, 664
  %t78 = call ptr @malloc(i64 %t77)
  store ptr %t78, ptr %h.75
  %t82 = load ptr, ptr %h.75
  %t83 = icmp ne ptr %t82, null
  %t84 = xor i1 %t83, true
  %t85 = zext i1 %t84 to i32
  %t86 = icmp ne i32 %t85, 0
  br i1 %t86, label %L79, label %L81
L79:
  ret i32 1
L81:
  %t89 = load %struct.big, ptr %b.2
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t90, ptr align 8 %b.2, i64 664, i1 false)
  call void @twice(ptr sret(%struct.big) align 8 %t88, ptr byval(%struct.big) align 8 %t90)
  %t91 = load %struct.big, ptr %t88
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t92, ptr align 8 %t88, i64 664, i1 false)
  call void @twice(ptr sret(%struct.big) align 8 %t87, ptr byval(%struct.big) align 8 %t92)
  %t93 = load %struct.big, ptr %t87
  %t94 = load ptr, ptr %h.75
  %t95 = sext i32 0 to i64
  %t96 = getelementptr inbounds %struct.big, ptr %t94, i64 %t95
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t96, ptr align 8 %t87, i64 664, i1 false)
  %t97 = load ptr, ptr %h.75
  %t98 = sext i32 0 to i64
  %t99 = getelementptr inbounds %struct.big, ptr %t97, i64 %t98
  %t100 = load %struct.big, ptr %t99
  %t101 = load ptr, ptr %h.75
  %t102 = sext i32 1 to i64
  %t103 = getelementptr inbounds %struct.big, ptr %t101, i64 %t102
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t103, ptr align 8 %t99, i64 664, i1 false)
  %t107 = load i32, ptr @idx
  %t108 = icmp sgt i32 %t107, 2
  br i1 %t108, label %L104, label %L105
L104:
  %t109 = load ptr, ptr %h.75
  %t110 = sext i32 1 to i64
  %t111 = getelementptr inbounds %struct.big, ptr %t109, i64 %t110
  %t112 = load %struct.big, ptr %t111
  br label %L106
L105:
  %t113 = load %struct.big, ptr %a.1
  br label %L106
L106:
  %t114 = phi %struct.big [ %t112, %L104 ], [ %t113, %L105 ]
  %t115 = load ptr, ptr %h.75
  %t116 = sext i32 2 to i64
  %t117 = getelementptr inbounds %struct.big, ptr %t115, i64 %t116
  store %struct.big %t114, ptr %t117
  %t118 = load ptr, ptr %h.75
  %t119 = sext i32 1 to i64
  %t120 = getelementptr inbounds %struct.big, ptr %t118, i64 %t119
  %t121 = getelementptr inbounds %struct.big, ptr %t120, i32 0, i32 1
  %t122 = load i32, ptr %t121
  %t123 = load ptr, ptr %h.75
  %t124 = sext i32 2 to i64
  %t125 = getelementptr inbounds %struct.big, ptr %t123, i64 %t124
  %t126 = getelementptr inbounds %struct.big, ptr %t125, i32 0, i32 1
  %t127 = load i32, ptr %t126
  %t128 = load ptr, ptr %h.75
  %t129 = sext i32 2 to i64
  %t130 = getelementptr inbounds %struct.big, ptr %t128, i64 %t129
  %t131 = call i32 @sum(ptr %t130, i64 664)
  %t132 = call i32 (ptr, ...) @printf(ptr @.str.7, i32 %t122, i32 %t127, i32 %t131)
  call void @llvm.memset.p0.i64(ptr align 8 %w.133, i8 0, i64 952, i1 false)
  %t134 = getelementptr inbounds %struct.holds, ptr %w.133, i32 0, i32 0
  %t135 = trunc i32 0 to i8
  store i8 %t135, ptr %t134
  %t136 = getelementptr inbounds %struct.holds, ptr %w.133, i32 0, i32 1
  %t137 = getelementptr inbounds %struct.pk, ptr %t136, i32 0, i32 1
  %t138 = sext i32 3 to i64
  %t139 = getelementptr inbounds i32, ptr %t137, i64 %t138
  store i32 9, ptr %t139, align 1
  %t140 = load ptr, ptr %h.75
  %t141 = sext i32 2 to i64
  %t142 = getelementptr inbounds %struct.big, ptr %t140, i64 %t141
  %t143 = load %struct.big, ptr %t142
  %t144 = getelementptr inbounds %struct.holds, ptr %w.133, i32 0, i32 2
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t144, ptr align 8 %t142, i64 664, i1 false)
  %t146 = load %struct.holds, ptr %w.133
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %w2.145, ptr align 8 %w.133, i64 952, i1 false)
  %t148 = getelementptr inbounds %struct.holds, ptr %w2.145, i32 0, i32 1
  %t149 = load %struct.pk, ptr %t148
  call void @llvm.memcpy.p0.p0.i64(ptr align 1 %q.147, ptr align 1 %t148, i64 281, i1 false)
  %t150 = load %struct.pk, ptr %q.147
  %t151 = getelementptr inbounds %struct.holds, ptr %w2.145, i32 0, i32 1
  call void @llvm.memcpy.p0.p0.i64(ptr align 1 %t151, ptr align 1 %q.147, i64 281, i1 false)
  %t152 = getelementptr inbounds %struct.holds, ptr %w2.145, i32 0, i32 1
  %t153 = load %struct.pk, ptr %t152
  %t154 = getelementptr inbounds %struct.holds, ptr %w.133, i32 0, i32 1
  call void @llvm.memcpy.p0.p0.i64(ptr align 1 %t154, ptr align 1 %t152, i64 281, i1 false)
  %t155 = getelementptr inbounds %struct.pk, ptr %q.147, i32 0, i32 1
  %t156 = sext i32 3 to i64
  %t157 = getelementptr inbounds i32, ptr %t155, i64 %t156
  %t158 = load i32, ptr %t157, align 1
  %t159 = getelementptr inbounds %struct.holds, ptr %w.133, i32 0, i32 1
  %t160 = getelementptr inbounds %struct.pk, ptr %t159, i32 0, i32 1
  %t161 = sext i32 3 to i64
  %t162 = getelementptr inbounds i32, ptr %t160, i64 %t161
  %t163 = load i32, ptr %t162, align 1
  %t164 = getelementptr inbounds %struct.holds, ptr %w2.145, i32 0, i32 2
  %t165 = call i32 @sum(ptr %t164, i64 664)
  %t166 = call i32 (ptr, ...) @printf(ptr @.str.8, i32 %t158, i32 %t163, i32 %t165)
  call void @llvm.memset.p0.i64(ptr align 8 %init.167, i8 0, i64 664, i1 false)
  %t168 = getelementptr inbounds %struct.big, ptr %init.167, i32 0, i32 0
  call void @llvm.memset.p0.i64(ptr align 1 %t168, i8 0, i64 300, i1 false)
  %t169 = getelementptr inbounds i8, ptr %t168, i64 0
  store i8 97, ptr %t169
  %t170 = getelementptr inbounds i8, ptr %t168, i64 1
  store i8 98, ptr %t170
  %t171 = getelementptr inbounds i8, ptr %t168, i64 2
  store i8 99, ptr %t171
  %t172 = getelementptr inbounds i8, ptr %t168, i64 3
  store i8 0, ptr %t172
  %t173 = getelementptr inbounds %struct.big, ptr %init.167, i32 0, i32 1
  store i32 4, ptr %t173
  %t174 = getelementptr inbounds %struct.big, ptr %init.167, i32 0, i32 2
  call void @llvm.memset.p0.i64(ptr align 8 %t174, i8 0, i64 320, i1 false)
  %t175 = getelementptr inbounds double, ptr %t174, i64 0
  store double 0x3FF8000000000000, ptr %t175
  call void @llvm.memset.p0.i64(ptr align 1 %text.176, i8 0, i64 400, i1 false)
  %t177 = getelementptr inbounds i8, ptr %text.176, i64 0
  store i8 104, ptr %t177
  %t178 = getelementptr inbounds i8, ptr %text.176, i64 1
  store i8 101, ptr %t178
  %t179 = getelementptr inbounds i8, ptr %text.176, i64 2
  store i8 108, ptr %t179
  %t180 = getelementptr inbounds i8, ptr %text.176, i64 3
  store i8 108, ptr %t180
  %t181 = getelementptr inbounds i8, ptr %text.176, i64 4
  store i8 111, ptr %t181
  %t182 = getelementptr inbounds i8, ptr %text.176, i64 5
  store i8 0, ptr %t182
  %t183 = call i32 @sum(ptr %init.167, i64 664)
  %t184 = call i32 @sum(ptr %text.176, i64 400)
  %t185 = call i32 (ptr, ...) @printf(ptr @.str.9, i32 %t183, i32 %t184)
  %t187 = load %struct.big, ptr %a.1
  store volatile %struct.big %t187, ptr %vo.186
  %t189 = load volatile %struct.big, ptr %vo.186
  store %struct.big %t189, ptr %back.188
  %t190 = call i32 @sum(ptr %back.188, i64 664)
  %t191 = call i32 (ptr, ...) @printf(ptr @.str.10, i32 %t190)
  store ptr %a.1, ptr %pa.192
  store ptr %b.2, ptr %pb.193
  %t194 = load ptr, ptr %pb.193
  %t195 = load %struct.big, ptr %t194
  %t196 = load ptr, ptr %pa.192
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %t196, ptr align 8 %t194, i64 664, i1 false)
  %t197 = load ptr, ptr %pb.193
  %t198 = getelementptr inbounds %struct.big, ptr %t197, i32 0, i32 1
  store i32 77, ptr %t198
  %t199 = load ptr, ptr %pa.192
  %t200 = getelementptr inbounds %struct.big, ptr %t199, i32 0, i32 1
  %t201 = load i32, ptr %t200
  %t202 = load ptr, ptr %pb.193
  %t203 = getelementptr inbounds %struct.big, ptr %t202, i32 0, i32 1
  %t204 = load i32, ptr %t203
  %t205 = call i32 (ptr, ...) @printf(ptr @.str.11, i32 %t201, i32 %t204)
  call void @llvm.memset.p0.i64(ptr align 8 %t207, i8 0, i64 664, i1 false)
  %t208 = getelementptr inbounds %struct.big, ptr %t207, i32 0, i32 1
  store i32 12, ptr %t208
  %t209 = load %struct.big, ptr %t207
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %lit.206, ptr align 8 %t207, i64 664, i1 false)
  call void @llvm.memset.p0.i64(ptr align 8 %t210, i8 0, i64 664, i1 false)
  %t211 = getelementptr inbounds %struct.big, ptr %t210, i32 0, i32 1
  %t212 = getelementptr inbounds %struct.big, ptr %lit.206, i32 0, i32 1
  %t213 = load i32, ptr %t212
  %t214 = add nsw i32 %t213, 1
  store i32 %t214, ptr %t211
  %t215 = getelementptr inbounds %struct.big, ptr %t210, i32 0, i32 3
  store [9 x %struct.anon.0] zeroinitializer, ptr %t215
  %t216 = getelementptr inbounds %struct.anon.0, ptr %t215, i64 2
  store %struct.anon.0 zeroinitializer, ptr %t216
  %t217 = getelementptr inbounds %struct.anon.0, ptr %t216, i32 0, i32 0
  %t218 = trunc i32 1 to i16
  store i16 %t218, ptr %t217
  %t219 = getelementptr inbounds %struct.anon.0, ptr %t216, i32 0, i32 1
  %t220 = trunc i32 2 to i16
  store i16 %t220, ptr %t219
  %t221 = load %struct.big, ptr %t210
  call void @llvm.memcpy.p0.p0.i64(ptr align 8 %lit.206, ptr align 8 %t210, i64 664, i1 false)
  %t222 = getelementptr inbounds %struct.big, ptr %lit.206, i32 0, i32 1
  %t223 = load i32, ptr %t222
  %t224 = getelementptr inbounds %struct.big, ptr %lit.206, i32 0, i32 3
  %t225 = sext i32 2 to i64
  %t226 = getelementptr inbounds %struct.anon.0, ptr %t224, i64 %t225
  %t227 = getelementptr inbounds %struct.anon.0, ptr %t226, i32 0, i32 1
  %t228 = load i16, ptr %t227
  %t229 = sext i16 %t228 to i32
  %t230 = getelementptr inbounds %struct.big, ptr %lit.206, i32 0, i32 0
  %t231 = sext i32 0 to i64
  %t232 = getelementptr inbounds i8, ptr %t230, i64 %t231
  %t233 = load i8, ptr %t232
  %t234 = sext i8 %t233 to i32
  %t235 = call i32 (ptr, ...) @printf(ptr @.str.12, i32 %t223, i32 %t229, i32 %t234)
  %t236 = load ptr, ptr %h.75
  call void @free(ptr %t236)
  ret i32 0
}

declare void @free(ptr)
declare ptr @malloc(i64)
declare i32 @printf(ptr, ...)
declare void @llvm.memset.p0.i64(ptr, i8, i64, i1)
declare void @llvm.memcpy.p0.p0.i64(ptr, ptr, i64, i1)
declare ptr @memset(ptr, i32, i64)
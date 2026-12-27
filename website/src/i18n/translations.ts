export type Locale = 'en' | 'vi';

export interface PopoverEntry {
  id: string;
  tabLabel: string;
  benefitTag: string;
  title: string;
  description: string;
  bullets: string[];
  image: string;
  alt: string;
}

export interface ShortcutItem {
  keys: string;
  action: string;
  detail: string;
  category: 'ink' | 'study' | 'file';
}

export interface ReleaseNote {
  version: string;
  date: string;
  summary: string;
  points: string[];
}

export interface ArchiveEntry {
  path: string;
  mode: string;
  desc: string;
}

export interface PersonaCard {
  id: 'student' | 'researcher' | 'teacher';
  audience: string;
  title: string;
  summary: string;
  highlights: string[];
  shortcutHint: string;
}

export interface StoryAct {
  timeLabel: string;
  title: string;
  desc: string;
  badge: string;
}

export interface ComparisonCard {
  href: string;
  badge: string;
  title: string;
  summary: string;
}

export interface FaqEntry {
  question: string;
  answer: string;
}

export interface TranslationPack {
  htmlLang: string;
  docTitle: string;
  docDescription: string;
  skipToContent: string;
  nav: {
    bench: string;
    personas: string;
    story: string;
    tools: string;
    speed: string;
    download: string;
    github: string;
    menuOpen: string;
    menuClose: string;
  };
  hero: {
    titleLine1: string;
    titleLine2: string;
    lead: string;
    audiences: string[];
    primaryCta: string;
    secondaryTryCta: string;
    primaryMeta: string;
    secondaryPortable: string;
    secondaryLinux: string;
    specs: {
      value: string;
      label: string;
    }[];
    toggleBlackboard: string;
    toggleLight: string;
    curtainAria: string;
    labelLight: string;
    labelDark: string;
    caption: string;
  };
  bench: {
    title: string;
    lead: string;
    windowTitle: string;
    webBadge: string;
    disclaimerTitle: string;
    disclaimerBody: string;
    toolPen: string;
    toolPencil: string;
    toolCalligraphy: string;
    toolHighlighter: string;
    toolLaser: string;
    toolEraser: string;
    widthLabels: {
      fine: string;
      medium: string;
      bold: string;
    };
    holdToShape: string;
    pencilOnly: string;
    undo: string;
    redo: string;
    clear: string;
    replay: string;
    audioDemoBtn: string;
    audioDemoPlaying: string;
    blackboardBtn: string;
    paperBtn: string;
    paperLabels: {
      cornell: string;
      math: string;
      ruled: string;
      isometric: string;
      dots: string;
    };
    prompts: {
      id: 'shape' | 'highlight' | 'laser' | 'blackboard';
      label: string;
    }[];
    snapToast: {
      circle: string;
      ellipse: string;
      rect: string;
      triangle: string;
      line: string;
    };
    hintShape: string;
    hintHighlight: string;
    hintLaser: string;
    hintEraser: string;
    hintDefault: string;
    statStrokes: string;
    statPaper: string;
    statMode: string;
    modeLight: string;
    modeDark: string;
    canvasAria: string;
    footerNote: string;
  };
  personas: {
    title: string;
    lead: string;
    cards: PersonaCard[];
  };
  story: {
    title: string;
    lead: string;
    acts: StoryAct[];
    audioPillLabel: string;
    splitPillLabel: string;
    laserPillLabel: string;
    insetCaption: string;
  };
  tools: {
    title: string;
    lead: string;
    items: PopoverEntry[];
  };
  loupe: {
    title: string;
    lead: string;
    vectorLabel: string;
    rasterLabel: string;
    hint: string;
  };
  precision: {
    title: string;
    lead: string;
    imageAlt: string;
    imageCaption: string;
    filterAll: string;
    filterInk: string;
    filterStudy: string;
    filterFile: string;
    shortcutHint: string;
    shortcuts: ShortcutItem[];
  };
  architecture: {
    title: string;
    lead: string;
    engineBadge: string;
    blockCaption: string;
    pillars: {
      title: string;
      tag: string;
      detail: string;
    }[];
    compareTitle: string;
    compareNote: string;
    metrics: {
      label: string;
      snsValue: string;
      electronValue: string;
      snsWidthPct: number;
      electronWidthPct: number;
    }[];
    calmTitle: string;
    calmBody: string;
  };
  format: {
    title: string;
    lead: string;
    archiveEntries: ArchiveEntry[];
    matrixTitle: string;
    colFormat: string;
    colOpen: string;
    colSave: string;
    colDrop: string;
    colNotes: string;
    rows: {
      ext: string;
      open: string;
      save: string;
      drop: string;
      notes: string;
    }[];
  };
  compareFaq: {
    title: string;
    lead: string;
    ctaLabel: string;
    cards: ComparisonCard[];
    faqTitle: string;
    faqs: FaqEntry[];
  };
  download: {
    title: string;
    lead: string;
    recommended: string;
    latestTagLabel: string;
    packages: {
      id: 'win-setup' | 'win-zip' | 'linux-deb' | 'linux-tar';
      os: string;
      name: string;
      size: string;
      desc: string;
      cta: string;
      fallbackUrl: string;
      assetPattern: string;
    }[];
    smartscreenTitle: string;
    smartscreenBody: string;
    copyBtn: string;
    copiedBtn: string;
    allReleasesLink: string;
    shaLink: string;
    changelogTitle: string;
    fullChangelogLink: string;
    releases: ReleaseNote[];
  };
  footer: {
    tagline: string;
    license: string;
    sourceCode: string;
    issues: string;
    security: string;
    changelog: string;
    scopeNote: string;
  };
}

export const TRANSLATIONS: Record<Locale, TranslationPack> = {
  vi: {
    htmlLang: 'vi',
    docTitle: 'Swift note S — Ứng dụng ghi chú viết tay & nghiên cứu PDF thuần gốc',
    docDescription:
      'Ứng dụng ghi chú viết tay, đọc giáo trình PDF trên 1.300 trang và giảng dạy trực tuyến cho Windows & Linux. Bộ cài 1.6 MB, tiêu thụ 0% CPU khi nghỉ, miễn phí cho học tập.',
    skipToContent: 'Bỏ qua đến nội dung chính',
    nav: {
      bench: 'Trải nghiệm',
      personas: 'Đối tượng',
      story: 'Quy trình',
      tools: 'Công cụ',
      speed: 'Hiệu năng',
      download: 'Tải về',
      github: 'GitHub',
      menuOpen: 'Mở menu',
      menuClose: 'Đóng menu',
    },
    hero: {
      titleLine1: 'Viết tay tự nhiên.',
      titleLine2: 'Mở giáo trình nghìn trang tức thì.',
      lead: 'Ứng dụng ghi chú viết tay, chú thích giáo trình PDF và giảng dạy trực tuyến được xây dựng thuần gốc cho Windows & Linux. Nét mực phản hồi tức thì, ghi âm bài giảng đồng bộ từng nét bút và chuyển sang Bảng Đen chỉ bằng một phím.',
      audiences: ['Học sinh & Sinh viên', 'Nghiên cứu sinh', 'Giảng viên trực tuyến'],
      primaryCta: 'Tải cho Windows (1.6 MB)',
      secondaryTryCta: 'Thử bộ công cụ trên web',
      primaryMeta: 'Bộ cài x64 · 1.6 MB · Không cần quyền quản trị',
      secondaryPortable: 'Bản chạy ngay Portable (.zip)',
      secondaryLinux: 'Bản Linux (.deb / .tar.gz)',
      specs: [
        { value: '1.6 MB', label: 'Bộ cài Windows gọn nhẹ' },
        { value: '0% CPU', label: 'Tiết kiệm pin suốt buổi học' },
        { value: '1.300+ trang', label: 'Mở tài liệu PDF nặng tức thì' },
        { value: 'Miễn phí', label: 'Cho học tập & giảng dạy' },
      ],
      toggleBlackboard: 'Phím B · Chế độ Bảng Đen',
      toggleLight: 'Phím B · Về trang giấy sáng',
      curtainAria: 'Kéo để so sánh trang giấy sáng và chế độ Bảng Đen giảng dạy',
      labelLight: 'Giấy sáng ban ngày',
      labelDark: 'Bảng Đen giảng dạy (B)',
      caption: 'Ảnh chụp thực tế từ SwiftNoteS.exe: cùng một trang tài liệu chuyển đổi sang Bảng Đen trên GPU mà không làm thay đổi nét mực gốc.',
    },
    bench: {
      title: 'Làm quen bộ công cụ ngay trên trình duyệt.',
      lead: 'Khám phá cách bố trí 5 đầu bút, tẩy cắt đoạn, tự động nắn hình học, thu âm đồng bộ nét viết và 5 mẫu giấy học tập trước khi tải ứng dụng.',
      windowTitle: 'Bai_4_Song_Dien_Tu.swnote',
      webBadge: 'Mô phỏng trên Web',
      disclaimerTitle: 'Lưu ý về bản mô phỏng trình duyệt:',
      disclaimerBody:
        'Khu vực này chỉ mô phỏng trực quan cách hoạt động của các công cụ để bạn dùng thử nhanh. Do giới hạn của trình duyệt về tần số nhận tín hiệu bút và độ trễ khung hình, trải nghiệm viết thực tế trên ứng dụng gốc Swift note S mượt mà, chính xác và nhạy hơn rõ rệt.',
      toolPen: 'Bút mực',
      toolPencil: 'Bút chì',
      toolCalligraphy: 'Thư pháp 40°',
      toolHighlighter: 'Dạ quang',
      toolLaser: 'Đèn Laser',
      toolEraser: 'Tẩy cắt nét',
      widthLabels: {
        fine: 'Nét mảnh',
        medium: 'Nét vừa',
        bold: 'Nét đậm',
      },
      holdToShape: 'Giữ bút nắn hình',
      pencilOnly: 'Chỉ tẩy chì',
      undo: 'Hoàn tác',
      redo: 'Làm lại',
      clear: 'Xóa trang',
      replay: 'Viết lại mẫu',
      audioDemoBtn: 'Nghe đồng bộ nét viết',
      audioDemoPlaying: 'Đang phát đồng bộ...',
      blackboardBtn: 'Bảng Đen (B)',
      paperBtn: 'Giấy sáng (B)',
      paperLabels: {
        cornell: 'Sổ Cornell',
        math: 'Ô ly Toán',
        ruled: 'Kẻ ngang',
        isometric: 'Lưới 3D',
        dots: 'Chấm bi',
      },
      prompts: [
        { id: 'shape', label: '1. Vẽ hình tròn rồi giữ yên 0.4s' },
        { id: 'highlight', label: '2. Tô dạ quang đè lên công thức' },
        { id: 'laser', label: '3. Dùng Đèn Laser chỉ bài' },
        { id: 'blackboard', label: '4. Nhấn phím B bật Bảng Đen' },
      ],
      snapToast: {
        circle: 'Đã tự nắn thành Hình tròn',
        ellipse: 'Đã tự nắn thành Hình elip',
        rect: 'Đã tự nắn thành Hình chữ nhật',
        triangle: 'Đã tự nắn thành Hình tam giác',
        line: 'Đã tự nắn thành Đường thẳng',
      },
      hintShape: 'Gợi ý: Vẽ đường thẳng, tam giác, chữ nhật hoặc hình tròn rồi giữ yên đầu bút 0.4 giây để tự động nắn thẳng.',
      hintHighlight: 'Gợi ý: Tô trực tiếp lên dòng chữ; lớp dạ quang luôn nằm bên dưới để không che khuất nét mực.',
      hintLaser: 'Gợi ý: Di chuyển để dẫn dắt sự chú ý khi giảng bài; tia laser tự mờ dần sau 1 giây.',
      hintEraser: 'Gợi ý: Kéo qua nét mực để cắt gọn đúng đoạn chạm. Bật “Chỉ tẩy chì” để dọn nét phác thảo mà giữ nguyên nét mực chính.',
      hintDefault: 'Thử viết bằng chuột, trackpad hoặc bút cảm ứng. Nhấn phím B bất kỳ lúc nào để chuyển sang Bảng Đen.',
      statStrokes: 'Số nét',
      statPaper: 'Mẫu giấy',
      statMode: 'Chế độ',
      modeLight: 'Giấy sáng',
      modeDark: 'Bảng Đen',
      canvasAria: 'Bảng mô phỏng công cụ viết tay Swift note S trên trình duyệt',
      footerNote: 'Chữ viết mẫu được trích trực tiếp từ nét viết tay thật của tác giả.',
    },
    personas: {
      title: 'Phù hợp cho từng nhu cầu học tập và giảng dạy.',
      lead: 'Từ việc ghi chép nhanh trên giảng đường, nghiên cứu tài liệu chuyên sâu đến giảng dạy trực tuyến mỗi tối, giao diện được tinh gọn để giữ trọn sự tập trung.',
      cards: [
        {
          id: 'student',
          audience: 'Học sinh & Sinh viên',
          title: 'Ghi chép mạch lạc và ôn tập có hệ thống.',
          summary:
            'Sổ Cornell, ô ly Toán và giấy kẻ ngang giữ độ sắc nét ở mọi tỷ lệ thu phóng. Chế độ Ghi âm đồng bộ gắn từng đoạn âm thanh vào đúng thời điểm bạn viết từng dòng chữ.',
          highlights: [
            'Lớp dạ quang luôn nằm dưới nét chữ giúp công thức rõ ràng',
            'Giữ yên đầu bút 0.4 giây để nắn thẳng đường kẻ và hình cơ bản',
            'Chạm lại nét chữ cũ để nghe đúng đoạn giảng bài tại thời điểm đó',
          ],
          shortcutHint: 'Thu âm đồng bộ: Ctrl + Shift + R',
        },
        {
          id: 'researcher',
          audience: 'Nghiên cứu sinh & Đọc tài liệu',
          title: 'Xử lý giáo trình hơn 1.300 trang không độ trễ.',
          summary:
            'Mở tài liệu gốc song song sổ ghi chú qua chế độ Chia đôi màn hình. Duyệt nhanh mục lục PDF, sao chép trích dẫn trực tiếp và soạn thảo công thức LaTeX hoàn toàn ngoại tuyến.',
          highlights: [
            'Nạp tài liệu PDF dung lượng lớn tức thì, không chiếm nhiều RAM',
            'Hai khung Chia đôi màn hình cuộn và thu phóng độc lập nhau',
            'Hỗ trợ gõ công thức LaTeX ($...$) ngoại tuyến, nhấp đúp để chỉnh sửa',
          ],
          shortcutHint: 'Chia đôi màn hình: Ctrl + \\',
        },
        {
          id: 'teacher',
          audience: 'Giảng viên & Giáo viên dạy Online',
          title: 'Giảng bài trên Bảng Đen dịu mắt và xuất tài liệu chuẩn in.',
          summary:
            'Chuyển đổi tức thì sang Bảng Đen phấn trắng chỉ với phím B để học viên theo dõi rõ ràng qua Zoom, Meet hay Teams. Tích hợp Đèn Laser, hình khối 3D có sẵn nét đứt và in ấn nền trắng.',
          highlights: [
            'Bảng Đen đảo màu bảo toàn sắc độ, hạn chế mỏi mắt khi dạy tối',
            'Đèn Laser dạng vệt mờ (Trail) và rọi sáng vùng trình chiếu (Spotlight)',
            'Thước kẻ nam châm bắt góc 15° cùng 14 hình khối STEM 3D',
          ],
          shortcutHint: 'Bảng Đen: B · Laser: P · In trắng: Ctrl + P',
        },
      ],
    },
    story: {
      title: 'Quy trình học tập và giảng dạy liền mạch suốt cả ngày.',
      lead: 'Cuộn xuống để theo dõi ba tình huống sử dụng thực tế: ghi bài trên giảng đường, nghiên cứu tài liệu dài và đứng lớp trực tuyến.',
      acts: [
        {
          timeLabel: '07:30 · Giảng đường',
          title: 'Ghi chép nhanh với âm thanh đồng bộ theo từng nét bút.',
          desc: 'Bộ ổn định nét viết giảm rung tay nhưng vẫn giữ nguyên góc nhọn của chữ viết. Khi ôn tập lại, từng nét mực viết trong lúc thu âm sẽ phát sáng nhẹ khớp theo tiến trình bài giảng.',
          badge: 'Đang thu âm · Đồng bộ nét viết',
        },
        {
          timeLabel: '14:00 · Thư viện',
          title: 'Giáo trình 1.300 trang bên trái, vở Cornell và LaTeX bên phải.',
          desc: 'Chế độ Chia đôi màn hình (Ctrl+\\) cho phép đọc tài liệu PDF và ghi chép song song. Hỗ trợ mục lục PDF, sao chép văn bản gốc, gõ LaTeX ngoại tuyến và tìm kiếm tiếng Việt không dấu.',
          badge: 'Split-View · PDF & Cornell',
        },
        {
          timeLabel: '20:00 · Lớp học trực tuyến',
          title: 'Chuyển Bảng Đen bằng phím B, dẫn dắt bằng Laser và hình 3D.',
          desc: 'Màu mực sáng rõ trên nền Bảng Đen giúp học viên dễ quan sát qua chia sẻ màn hình. Kết hợp thước xoay chính xác -30.0° và khối 3D tự động kẻ nét đứt cạnh khuất.',
          badge: 'Bảng Đen · Laser & Hình 3D',
        },
      ],
      audioPillLabel: 'Bài giảng Vật lý · 14:22',
      splitPillLabel: 'Giáo trình 2/4 · LaTeX ngoại tuyến',
      laserPillLabel: 'Đang trình chiếu Bảng Đen',
      insetCaption: 'Thước xoay -30.0° trên lưới Isometric 3D',
    },
    tools: {
      title: 'Bảng điều khiển trực quan chụp thực tế từ ứng dụng.',
      lead: 'Mỗi tính năng được bố trí gọn gàng để bạn thao tác ngay mà không cần tìm kiếm qua nhiều lớp menu. Chọn từng mục để xem ảnh chụp 1:1 từ SwiftNoteS.exe.',
      items: [
        {
          id: 'pen-rgba',
          tabLabel: 'Bút & Bảng màu',
          benefitTag: '5 đầu bút & lưu màu yêu thích',
          title: 'Tinh chỉnh nét mực và đổi màu hàng loạt sau khi viết',
          description:
            'Chuyển đổi giữa bút mực, bút chì, bút thư pháp 40° và hai dạng dạ quang. Lưu sẵn các màu thường dùng và đổi màu cả nhóm chữ đã viết chỉ trong một bước hoàn tác.',
          bullets: [
            'Thanh chỉnh độ dày phi tuyến phù hợp cả chữ viết nhỏ lẫn tiêu đề lớn',
            'Hỗ trợ tới 10 khe bút nhanh chuyển đổi tức thì bằng phím số 1 đến 0',
            'Bảng màu lưu riêng dùng chung cho cả nét viết tay và khung văn bản',
          ],
          image: './assets/popovers/popover-pen-rgba.png',
          alt: 'Ảnh chụp bảng chọn đầu bút và bảng màu tùy chỉnh trong SwiftNoteS.exe',
        },
        {
          id: 'shapes-3d',
          tabLabel: '14 Hình STEM & 3D',
          benefitTag: 'Tự động vẽ nét đứt cạnh khuất',
          title: 'Chèn hệ trục tọa độ, hình học phẳng và khối 3D chuẩn xác',
          description:
            'Cung cấp sẵn hệ trục 2D, đa giác, hình lập phương và hình chóp 3D kèm cạnh khuất nét đứt tự động và điểm điều chỉnh chiều sâu, phục vụ tốt các môn Toán, Lý và Kỹ thuật.',
          bullets: [
            'Tự động hiển thị nét đứt cho các cạnh bị che khuất của khối 3D',
            'Nhấn ra vùng trống để thoát khung chọn và tiếp tục viết ngay',
            'Tẩy cắt đoạn có thể xóa riêng từng cạnh của hình khối mà giữ nguyên phần còn lại',
          ],
          image: './assets/popovers/popover-shapes-3d.png',
          alt: 'Ảnh chụp bảng 14 hình khối STEM và 3D trong SwiftNoteS.exe',
        },
        {
          id: 'gamma',
          tabLabel: 'Độ nhạy lực nhấn',
          benefitTag: 'Tùy chỉnh theo từng loại bút',
          title: 'Hiệu chỉnh độ thanh đậm khớp với thói quen tỳ tay',
          description:
            'Điều chỉnh đường cong phản hồi lực nhấn trực quan cho bút Surface, Wacom, Huion hay XP-Pen. Cho phép bật dự đoán đầu ngòi, thời gian giữ nắn hình và cử chỉ gạch để tẩy.',
          bullets: [
            'Đồ thị lực nhấn cập nhật trực tiếp theo thời gian thực khi kéo thanh trượt',
            'Giảm rung tay khi viết chậm nhưng vẫn giữ độ sắc của góc chữ',
            'Tùy biến thời gian giữ bút trước khi tự động nắn thành hình học',
          ],
          image: './assets/popovers/modal-settings-gamma.png',
          alt: 'Ảnh chụp mục chỉnh đường cong lực nhấn trong phần Cài đặt SwiftNoteS.exe',
        },
        {
          id: 'paper',
          tabLabel: '7 Mẫu giấy học tập',
          benefitTag: 'Sắc nét tới mức phóng to 800%',
          title: 'Đa dạng mẫu vở từ Cornell, ô ly Toán đến khuông nhạc',
          description:
            'Chuyển đổi nhanh giữa giấy trắng, kẻ ngang, ô ly Toán, chấm bi, sổ Cornell, lưới Isometric 3D và khuông nhạc. Đường kẻ vector giữ nguyên độ mảnh dù thu phóng sâu.',
          bullets: [
            'Tùy chỉnh khoảng cách dòng kẻ phù hợp với cỡ chữ cá nhân',
            'Áp dụng cho riêng trang hiện tại hoặc đồng loạt toàn bộ quyển sổ',
            'Tự động điều chỉnh độ tương phản dịu mắt khi bật Bảng Đen',
          ],
          image: './assets/popovers/popover-paper-templates.png',
          alt: 'Ảnh chụp bảng chọn 7 mẫu giấy học tập trong SwiftNoteS.exe',
        },
        {
          id: 'eraser',
          tabLabel: 'Tẩy thông minh',
          benefitTag: 'Tẩy cắt đoạn & Chỉ tẩy chì',
          title: 'Dọn sạch nét phác thảo mà giữ nguyên bài ghi chính thức',
          description:
            'Lựa chọn giữa tẩy nguyên nét hoặc tẩy cắt chính xác theo đoạn với ba kích thước. Chế độ “Chỉ tẩy bút chì” giúp loại bỏ đường dựng hình nháp mà không ảnh hưởng tới nét mực.',
          bullets: [
            'Tự động quay về cây bút vừa dùng ngay sau khi hoàn tất thao tác tẩy',
            'Bảo vệ toàn bộ nét bút mực, thư pháp và dạ quang khi bật Chỉ tẩy chì',
            'Mỗi lần tẩy được gom thành một bước hoàn tác Ctrl + Z gọn gàng',
          ],
          image: './assets/popovers/popover-eraser-smart.png',
          alt: 'Ảnh chụp bảng cấu hình tẩy thông minh trong SwiftNoteS.exe',
        },
        {
          id: 'vault-e2ee',
          tabLabel: 'Lưu trữ & Bảo mật',
          benefitTag: 'Đồng bộ OneDrive & Google Drive',
          title: 'Đồng bộ nhiều thiết bị an toàn và khóa mật khẩu ngoại tuyến',
          description:
            'Trỏ trực tiếp thư mục sổ tay tới OneDrive, Google Drive hoặc Syncthing. Cơ chế lưu chống xung đột bảo toàn dữ liệu khi sửa trên nhiều máy, kèm tùy chọn mã hóa đầu cuối bảo mật.',
          bullets: [
            'Chọn nhanh thư mục OneDrive hoặc Google Drive có sẵn chỉ với một lần nhấp',
            'Tự động tách bản sao an toàn nếu phát hiện tệp vừa được cập nhật từ máy khác',
            'Tùy chọn mã hóa bảo vệ tài liệu nghiên cứu và đề thi nội bộ kèm mã khôi phục',
          ],
          image: './assets/popovers/modal-settings-vault-e2ee.png',
          alt: 'Ảnh chụp cài đặt Kho lưu trữ và Bảo mật trong SwiftNoteS.exe',
        },
      ],
    },
    loupe: {
      title: 'Sắc nét tuyệt đối ở mức phóng to 800%.',
      lead: 'Di chuyển kính lúp qua phương trình và mạch vẽ bên dưới để thấy sự khác biệt giữa nét mực vector thuần túy trên Swift note S và ảnh chụp điểm ảnh thông thường.',
      vectorLabel: 'Vector trên SNS · Sắc nét mọi tỷ lệ',
      rasterLabel: 'Ảnh điểm ảnh thường · Bị vỡ hạt khi phóng to',
      hint: 'Di chuyển chuột hoặc chạm kéo trên vùng kính lúp để kiểm tra độ sắc nét ở 800%.',
    },
    precision: {
      title: 'Thước xoay 3D & hệ thống phím tắt tối ưu cho bảng vẽ.',
      lead: 'Một tay thao tác bút trên Wacom, Huion hay Surface, tay còn lại chuyển đổi công cụ tức thì qua bàn phím để duy trì nhịp viết liên tục.',
      imageAlt: 'Ảnh chụp thực tế lưới Isometric 3D, 4 loại đầu bút, hình khối 3D và thước xoay -30.0 độ trên SwiftNoteS.exe',
      imageCaption: 'Ảnh chụp thực tế: vẽ hình không gian với thước Pro Ruler bắt dính góc -30.0° trên lưới Isometric 3D.',
      filterAll: 'Tất cả',
      filterInk: 'Viết & Vẽ',
      filterStudy: 'Giảng bài & PDF',
      filterFile: 'In & Lưu tệp',
      shortcutHint: 'Chọn nhóm tác vụ hoặc nhấn trực tiếp phím trên bàn phím để tra cứu chức năng.',
      shortcuts: [
        { keys: 'I', action: 'Bút viết', detail: 'Chuyển về bút viết với 10 khe màu nhanh (phím 1 đến 0) và chế độ tự nắn hình.', category: 'ink' },
        { keys: 'E', action: 'Cục tẩy', detail: 'Tẩy nguyên nét hoặc cắt từng đoạn. Nhấn lại phím E để bật chế độ Chỉ tẩy chì.', category: 'ink' },
        { keys: 'S', action: 'Chọn khung chữ nhật', detail: 'Khoanh vùng nét viết, hình khối và ảnh để di chuyển, thu phóng hoặc đổi màu.', category: 'ink' },
        { keys: 'L', action: 'Chọn tự do Lasso', detail: 'Khoanh tròn chính xác nhóm chữ cần gom lại, nhân bản hoặc sắp xếp bố cục.', category: 'ink' },
        { keys: 'G', action: '14 Hình STEM & 3D', detail: 'Mở bảng chèn nhanh hệ trục tọa độ, hình hộp lập phương và hình chóp 3D.', category: 'ink' },
        { keys: 'T', action: 'Khung chữ & LaTeX', detail: 'Hỗ trợ gõ tiếng Việt qua UniKey / EVKey và soạn công thức toán ngoại tuyến ($...$).', category: 'study' },
        { keys: 'V', action: 'Kéo giãn dòng', detail: 'Tạo thêm khoảng trống giữa bài giảng bằng cách dịch chuyển toàn bộ nội dung bên dưới.', category: 'study' },
        { keys: 'R', action: 'Thước kẻ & Đo góc', detail: 'Thước nam châm bắt dính theo nấc 15° khi giữ Shift, hỗ trợ dựng trục 3D.', category: 'study' },
        { keys: 'P', action: 'Đèn chỉ Laser', detail: 'Chuyển đổi giữa tia mờ dần và đèn rọi vùng trình chiếu khi dạy trực tuyến.', category: 'study' },
        { keys: 'B', action: 'Chế độ Bảng Đen', detail: 'Đảo màu tức thì giữa giấy sáng và Bảng Đen phấn trắng mà không đổi dữ liệu gốc.', category: 'study' },
        { keys: 'Tab', action: 'Chế độ Tập trung', detail: 'Ẩn toàn bộ thanh công cụ để dành trọn màn hình cho trang viết và tài liệu.', category: 'study' },
        { keys: 'F6', action: 'Duyệt phím thanh công cụ', detail: 'Điều hướng toàn bộ công cụ bằng bàn phím đáp ứng tiêu chuẩn trợ năng.', category: 'file' },
        { keys: 'Ctrl+\\', action: 'Chia đôi màn hình', detail: 'Đặt giáo trình PDF song song sổ ghi chú với khả năng cuộn và thu phóng độc lập.', category: 'study' },
        { keys: 'Ctrl+P', action: 'In giấy trắng sạch mực', detail: 'In tài liệu nền trắng tiết kiệm mực ngay cả khi đang soạn bài trên Bảng Đen.', category: 'file' },
        { keys: 'Ctrl+Shift+E', action: 'Xuất PDF vector', detail: 'Xuất tệp PDF sắc nét giữ nguyên lớp văn bản gốc có thể tìm kiếm để chia sẻ.', category: 'file' },
        { keys: 'Ctrl+Shift+R', action: 'Thu âm đồng bộ nét viết', detail: 'Ghi âm lời giảng trực tiếp trong sổ tay và liên kết thời gian theo từng nét bút.', category: 'file' },
      ],
    },
    architecture: {
      title: 'Tối ưu hiệu năng và thời lượng pin cho laptop học tập.',
      lead: 'Thay vì đóng gói kèm nhân trình duyệt web nặng nề, Swift note S được xây dựng thuần gốc cho Windows và Linux nhằm duy trì dung lượng gọn nhẹ, khởi động tức thì và giữ máy luôn mát mẻ.',
      engineBadge: 'Kiến trúc thuần gốc · Rust + C++20 GPU (Direct2D / Vulkan)',
      blockCaption: 'Tỷ lệ dung lượng cài đặt thực tế: 1 khối Swift note S (1.6 MB) so với ~120 khối ứng dụng nền web (~200+ MB).',
      pillars: [
        {
          title: 'Bộ cài chỉ 1.6 MB, sẵn sàng trong vài giây',
          tag: 'Không kèm trình duyệt ẩn',
          detail: 'Toàn bộ bộ cài đặt Windows chỉ chiếm 1.6 MB và không phụ thuộc thư viện ngoài, tải nhanh ngay cả trên mạng wifi trường học.',
        },
        {
          title: 'Tiêu thụ 0.0% CPU khi bạn ngừng viết',
          tag: 'Bảo toàn pin suốt ngày dài',
          detail: 'Khi bạn dừng bút để nghe giảng hoặc đọc sách, ứng dụng hoàn toàn ở trạng thái nghỉ, không chạy tác vụ ngầm làm nóng máy.',
        },
        {
          title: 'Mở nhiều giáo trình nặng vẫn tiết kiệm RAM',
          tag: 'Quản lý bộ nhớ thông minh',
          detail: 'Chỉ kết xuất những trang đang hiển thị trên màn hình, giúp máy tính xách tay mỏng nhẹ mở song song trình duyệt và phần mềm họp trực tuyến ổn định.',
        },
      ],
      compareTitle: 'Thông số đối chiếu thực tế',
      compareNote: 'So sánh với dải thông số phổ biến của các ứng dụng ghi chú đóng gói trên nền web (Electron).',
      metrics: [
        {
          label: 'Dung lượng bộ cài Windows',
          snsValue: '1.6 MB',
          electronValue: '180–320 MB',
          snsWidthPct: 4,
          electronWidthPct: 100,
        },
        {
          label: 'Mức dùng CPU khi đang đọc/nghe',
          snsValue: '0.0%',
          electronValue: '1–4%',
          snsWidthPct: 2,
          electronWidthPct: 76,
        },
        {
          label: 'Bộ nhớ RAM cho sách 1.300+ trang',
          snsValue: '≤ 80 MB',
          electronValue: '400–1,200 MB',
          snsWidthPct: 12,
          electronWidthPct: 92,
        },
        {
          label: 'Độ xê dịch nét khi nhấc bút lên',
          snsValue: '0.00 px',
          electronValue: '1–3 px',
          snsWidthPct: 2,
          electronWidthPct: 68,
        },
      ],
      calmTitle: 'Nét mực trước và sau khi nhấc bút khớp nhau chính xác 100%',
      calmBody:
        'Nét viết tay được giữ nguyên hình học từ lúc đặt ngòi bút đến khi hoàn tất, không bị giật nét hay lệch điểm trên mọi độ phân giải.',
    },
    format: {
      title: 'Dữ liệu thuộc toàn quyền sở hữu của bạn.',
      lead: 'Mỗi quyển sổ .swnote là một tệp lưu trữ cấu trúc mở tương thích chuẩn ZIP. Bạn có thể chủ động sao lưu, lưu trữ dài hạn và mở lại ngoại tuyến mà không phụ thuộc dịch vụ đám mây.',
      archiveEntries: [
        { path: 'mimetype', mode: 'Định danh', desc: 'Khai báo chuẩn tệp sổ tay mở Swift note S.' },
        { path: 'manifest.json', mode: 'Mục lục', desc: 'Cấu trúc thứ tự trang, tiêu đề và liên kết dấu thời gian âm thanh.' },
        { path: 'pages/p_<id>.snpage', mode: 'Dữ liệu nét', desc: 'Lưu tọa độ nét vector, lực nhấn, hình khối 3D và công thức LaTeX.' },
        { path: 'assets/pdf/<sha256>.pdf', mode: 'PDF nguyên bản', desc: 'Giữ nguyên tệp giáo trình PDF gốc và toàn bộ lớp chữ tìm kiếm.' },
        { path: 'assets/audio/<sha256>.wav', mode: 'Âm thanh', desc: 'Tệp ghi âm bài giảng đính kèm đồng bộ với thời điểm viết chữ.' },
        { path: 'crypto_header.json', mode: 'Tùy chọn', desc: 'Chỉ xuất hiện khi người dùng kích hoạt mã hóa mật khẩu bảo vệ.' },
      ],
      matrixTitle: 'Khả năng đọc và xuất định dạng',
      colFormat: 'Định dạng',
      colOpen: 'Mở',
      colSave: 'Lưu / Xuất',
      colDrop: 'Kéo thả',
      colNotes: 'Chi tiết hỗ trợ',
      rows: [
        { ext: '.swnote', open: 'Có', save: 'Có', drop: 'Mở tab', notes: 'Định dạng sổ tay mở gồm nét chữ, PDF, ghi âm và khóa bảo mật tùy chọn' },
        { ext: '.pdf', open: 'Có', save: 'Có', drop: 'Mở tab', notes: 'Đọc sách 1.300+ trang, in nền trắng và xuất PDF vector sắc nét' },
        { ext: '.xopp', open: 'Có', save: 'Có', drop: 'Mở tab', notes: 'Chuyển đổi hai chiều đa trang tương thích với Xournal++' },
        { ext: '.png / .jpg / .webp', open: 'Có', save: '.png', drop: 'Chèn ảnh', notes: 'Dán ảnh chụp đề bài (Ctrl+V), xoay và cắt gọn trực tiếp trên trang' },
      ],
    },
    compareFaq: {
      title: 'So sánh với các phần mềm quen thuộc & Câu hỏi thường gặp',
      lead: 'Nếu bạn đang chuyển từ Scrble Ink, Xournal++, OneNote hay Goodnotes trên Windows, các bảng đối chiếu trung thực dưới đây giúp bạn chọn đúng công cụ.',
      ctaLabel: 'Xem bảng so sánh chi tiết',
      cards: [
        {
          href: './vs-scrble-ink.html',
          badge: 'Thay thế Scrble Ink',
          title: 'Swift note S vs Scrble Ink',
          summary:
            'Giữ sự gọn nhẹ của thanh bút nổi trên Windows 10/11, đồng thời miễn phí hoàn toàn và bổ sung Split-View PDF 1.300+ trang, Offline LaTeX, thu âm đồng bộ và 14 hình 3D.',
        },
        {
          href: './vs-xournalpp.html',
          badge: 'Mở trực tiếp .xopp',
          title: 'Swift note S vs Xournal++',
          summary:
            'Tương thích hai chiều tệp .xopp của Xournal++ trên cả Windows & Linux, với bộ cài Windows thuần Direct2D 1.3 chỉ 1.6 MB, LaTeX không cần TeX Live và chế độ Bảng Đen.',
        },
        {
          href: './vs-onenote-goodnotes.html',
          badge: 'Khổ trang cố định & Ngoại tuyến',
          title: 'Swift note S vs OneNote & Goodnotes',
          summary:
            'In tài liệu Ctrl+P không bao giờ bị cắt ngang công thức như OneNote, không phụ thuộc trình duyệt web hay gói thuê bao đám mây và tiêu thụ 0% CPU khi nghỉ.',
        },
      ],
      faqTitle: 'Câu hỏi thường gặp',
      faqs: [
        {
          question: 'Swift note S khác gì so với Scrble Ink và Xournal++?',
          answer:
            'Swift note S miễn phí cho học tập và giảng dạy (PolyForm NC 1.0.0), chạy thuần gốc bằng Rust + C++20 Direct2D 1.3 trên Windows (bộ cài 1.6 MB) và hỗ trợ đọc giáo trình PDF hơn 1.300 trang, Split-View, Offline LaTeX ($...$), thu âm đồng bộ nét viết, hình khối 3D có cạnh khuất nét đứt và mở trực tiếp tệp .xopp của Xournal++.',
        },
        {
          question: 'Tôi có thể mở ghi chú .xopp cũ từ Xournal++ và giáo trình PDF nặng không?',
          answer:
            'Có. Bạn chỉ cần kéo thả trực tiếp tệp .xopp vào Swift note S để mở, chỉnh sửa hoặc lưu ngược lại định dạng .xopp. Giáo trình PDF trên 1.300 trang được nạp tức thì với bộ nhớ đệm giới hạn dưới 80 MB và hỗ trợ xuất PDF vector giữ nguyên chữ gốc.',
        },
        {
          question: 'Phần mềm có hỗ trợ bút Surface Pen, bảng vẽ Wacom, Huion và XP-Pen không?',
          answer:
            'Có. Trên Windows 10/11, ứng dụng nhận trực tiếp tín hiệu bút thô ở tần số 240Hz+ với lực nhấn và độ nghiêng đầy đủ, hỗ trợ tùy chỉnh đường cong Gamma và bộ làm mượt giữ góc nhọn cho Surface Pen, Wacom, Huion, XP-Pen và màn hình cảm ứng.',
        },
        {
          question: 'Giáo viên dạy online qua Zoom, Google Meet hoặc Microsoft Teams dùng như thế nào?',
          answer:
            'Bạn chỉ cần nhấn phím B để chuyển tức thì sang Bảng Đen phấn trắng dịu mắt, dùng Đèn Laser (phím P) dẫn dắt sự chú ý, chèn hình không gian 3D có nét đứt tự động và nhấn Ctrl+P để in handout nền trắng sạch mực gửi học viên.',
        },
        {
          question: 'Swift note S có miễn phí và dùng hoàn toàn ngoại tuyến không?',
          answer:
            'Có. Swift note S miễn phí cho cá nhân, học sinh, sinh viên, nghiên cứu sinh và giảng dạy phi thương mại; hoạt động 100% ngoại tuyến với tệp mở .swnote, không yêu cầu tài khoản hay thuê bao đám mây.',
        },
        {
          question: 'Vì sao Windows SmartScreen hiển thị cảnh báo ở lần mở đầu tiên?',
          answer:
            'Vì Swift note S là dự án mã nguồn mở độc lập chưa mua chứng chỉ ký số trả phí của Microsoft. Bạn chỉ cần chọn More info → Run anyway và có thể đối chiếu mã SHA-256 của từng bản phát hành trên GitHub Actions.',
        },
      ],
    },
    download: {
      title: 'Tải về Swift note S',
      lead: 'Miễn phí cho học sinh, sinh viên, nghiên cứu sinh, giảng viên và mục đích cá nhân phi thương mại (PolyForm NC 1.0.0). Không cần tài khoản, không thu thập dữ liệu.',
      recommended: 'Khuyên dùng',
      latestTagLabel: 'Phiên bản hiện hành:',
      packages: [
        {
          id: 'win-setup',
          os: 'Windows 10 / 11 · x64',
          name: 'Bộ cài đặt chuẩn (.exe)',
          size: '1.6 MB',
          desc: 'Đóng gói nén gọn nhẹ, cài đặt theo tài khoản người dùng không cần quyền Admin, tự tạo lối tắt và hỗ trợ kiểm tra cập nhật SHA-256.',
          cta: 'Tải bản .exe',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'win64-setup.exe',
        },
        {
          id: 'win-zip',
          os: 'Windows 10 / 11 · x64',
          name: 'Bản giải nén Portable (.zip)',
          size: '2.2 MB',
          desc: 'Chứa trực tiếp tệp thực thi SwiftNoteS.exe không qua cài đặt. Phù hợp mang theo trên USB hoặc dùng trên máy tính dùng chung.',
          cta: 'Tải bản .zip',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'win64.zip',
        },
        {
          id: 'linux-deb',
          os: 'Ubuntu / Zorin / Debian · x64',
          name: 'Gói cài Debian (.deb)',
          size: '3.1 MB',
          desc: 'Tự động cài đặt thư viện hệ thống cần thiết, thêm biểu tượng vào menu ứng dụng và liên kết loại tệp .swnote.',
          cta: 'Tải bản .deb',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'amd64.deb',
        },
        {
          id: 'linux-tar',
          os: 'Linux Đa bản phân phối · x64',
          name: 'Bản nén (.tar.gz)',
          size: '4.0 MB',
          desc: 'Phù hợp cho Fedora, Arch, openSUSE hoặc triển khai trong thư mục cá nhân.',
          cta: 'Tải bản .tar.gz',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'linux-x64.tar.gz',
        },
      ],
      smartscreenTitle: 'Hướng dẫn khi Windows SmartScreen hiển thị thông báo',
      smartscreenBody:
        'Do Swift note S là dự án mã nguồn mở phi thương mại chưa đăng ký chứng chỉ ký số trả phí của Microsoft, Windows có thể hiển thị hộp thoại “Windows protected your PC” trong lần khởi chạy đầu tiên. Bạn chỉ cần chọn More info → Run anyway. Mọi gói phát hành đều được biên dịch công khai trên GitHub Actions kèm mã kiểm tra SHA-256.',
      copyBtn: 'Sao chép lệnh kiểm tra',
      copiedBtn: 'Đã sao chép',
      allReleasesLink: 'Xem toàn bộ bản phát hành',
      shaLink: 'Mã kiểm tra & nhật ký build',
      changelogTitle: 'Cập nhật phiên bản gần đây',
      fullChangelogLink: 'Xem đầy đủ CHANGELOG.md',
      releases: [
        {
          version: 'v0.9.11',
          date: '26/12/2026',
          summary: 'Tối ưu tốc độ cuộn cho tài liệu dày và trang nhiều nét vẽ',
          points: [
            'Bổ sung bộ đệm trang khô trên GPU giúp cuộn qua các trang có hàng nghìn nét mực và hình khối mượt mà.',
            'Cắt vẽ nền giấy theo đúng khung nhìn hiện tại nhằm giữ ổn định tốc độ khung hình.',
          ],
        },
        {
          version: 'v0.9.10',
          date: '06/12/2026',
          summary: 'Hộp thoại chèn ảnh trực tiếp & giữ nguyên vùng chọn đối tượng',
          points: [
            'Bổ sung phím tắt Ctrl + Shift + I mở hộp thoại chọn ảnh PNG, JPG, WebP, BMP và GIF.',
            'Kéo di chuyển trang ở vùng trống bằng Bút không làm mất vùng chọn đối tượng hiện tại.',
          ],
        },
        {
          version: 'v0.9.9',
          date: '06/12/2026',
          summary: 'Cải thiện độ êm khi cuộn chuột và kéo trang trên màn hình tần số quét cao',
          points: [
            'Phản hồi cuộn tức thì ngay từ khung hình đầu tiên ở cả khung chính lẫn Chia đôi màn hình.',
            'Ổn định vận tốc kéo trang để loại bỏ hiện tượng giật cục khi nhận tín hiệu chuột dồn dập.',
          ],
        },
        {
          version: 'v0.9.8',
          date: '04/12/2026',
          summary: 'Tự động kiểm tra cập nhật & hiển thị PDF tối sắc nét',
          points: [
            'Bổ sung cơ chế cập nhật ngầm có xác thực SHA-256 trên Windows và hoàn thiện tài liệu Tiếng Việt.',
            'Giữ nguyên độ sắc nét của văn bản PDF ở chế độ tối lên tới tỷ lệ phóng to 800%.',
          ],
        },
        {
          version: 'v0.9.7',
          date: '03/12/2026',
          summary: 'Đa Tab, In trực tiếp Ctrl + P & Đổi màu nhóm chữ viết tay',
          points: [
            'Hỗ trợ mở tối đa 12 tài liệu trên thanh Tab và in trang nền trắng sạch mực từ chế độ Bảng Đen.',
            'Bổ sung bảng 14 hình khối STEM 3D tối giản và tùy chọn đổi màu cho nhóm nét viết đã chọn.',
          ],
        },
      ],
    },
    footer: {
      tagline: 'Ứng dụng ghi chú viết tay, nghiên cứu PDF và giảng dạy trực tuyến thuần gốc cho Windows & Linux.',
      license: 'Phát hành theo giấy phép PolyForm Noncommercial 1.0.0. Miễn phí cho học tập, nghiên cứu và giảng dạy phi thương mại.',
      sourceCode: 'Mã nguồn',
      issues: 'Báo lỗi & Góp ý',
      security: 'Bảo mật',
      changelog: 'Nhật ký thay đổi',
      scopeNote: 'Hỗ trợ Windows 10/11 (x64) và Linux (x64). Hiện chưa hỗ trợ macOS, iPadOS và Android.',
    },
  },
  en: {
    htmlLang: 'en',
    docTitle: 'Swift note S — Native Handwriting & PDF Study Workspace',
    docDescription:
      'A native handwriting, 1,300+ page PDF study, and online teaching workspace for Windows & Linux. 1.6 MB installer, 0% idle CPU, free for learning and teaching.',
    skipToContent: 'Skip to main content',
    nav: {
      bench: 'Preview',
      personas: 'Use Cases',
      story: 'Workflow',
      tools: 'Tools',
      speed: 'Performance',
      download: 'Download',
      github: 'GitHub',
      menuOpen: 'Open menu',
      menuClose: 'Close menu',
    },
    hero: {
      titleLine1: 'Write naturally on screen.',
      titleLine2: 'Open 1,300-page textbooks instantly.',
      lead: 'A native handwriting, PDF annotation, and live teaching workspace engineered for Windows & Linux. Enjoy immediate pen response, audio synced to every stroke, and one-key Blackboard Mode for evening lectures.',
      audiences: ['Students & Undergrads', 'Researchers', 'Online Lecturers'],
      primaryCta: 'Download for Windows (1.6 MB)',
      secondaryTryCta: 'Preview tools in browser',
      primaryMeta: 'x64 Setup · 1.6 MB · No Admin required',
      secondaryPortable: 'Portable Archive (.zip)',
      secondaryLinux: 'Linux (.deb / .tar.gz)',
      specs: [
        { value: '1.6 MB', label: 'Compact Windows installer' },
        { value: '0% CPU', label: 'Silent & battery-friendly at rest' },
        { value: '1,300+ pp', label: 'Opens heavy PDFs immediately' },
        { value: 'Free', label: 'For study & noncommercial teaching' },
      ],
      toggleBlackboard: 'Press B · Blackboard Mode',
      toggleLight: 'Press B · Light Paper Mode',
      curtainAria: 'Drag to compare light paper and classroom Blackboard Mode',
      labelLight: 'Daylight Paper',
      labelDark: 'Teaching Blackboard (B)',
      caption: 'Actual capture from SwiftNoteS.exe: the same notebook flips non-destructively to Blackboard directly on the GPU.',
    },
    bench: {
      title: 'Preview the toolset right in your browser.',
      lead: 'Explore the five brushes, segment eraser, Hold-to-Shape snapping, audio-synced stroke playback, and five paper templates before installing.',
      windowTitle: 'Lecture_4_Waves_Fields.swnote',
      webBadge: 'Browser Preview',
      disclaimerTitle: 'Browser Preview Notice:',
      disclaimerBody:
        'This interactive canvas is only a lightweight web simulation to help you explore the tools. Because web browsers restrict stylus polling rates and add frame buffering, actual handwriting inside the native Swift note S desktop app is noticeably smoother, faster, and more responsive.',
      toolPen: 'Pen',
      toolPencil: 'Pencil',
      toolCalligraphy: 'Calligraphy 40°',
      toolHighlighter: 'Highlighter',
      toolLaser: 'Laser',
      toolEraser: 'Segment Eraser',
      widthLabels: {
        fine: 'Fine',
        medium: 'Medium',
        bold: 'Bold',
      },
      holdToShape: 'Hold-to-Shape',
      pencilOnly: 'Pencil-Only',
      undo: 'Undo',
      redo: 'Redo',
      clear: 'Clear',
      replay: 'Replay sample',
      audioDemoBtn: 'Audio-Sync Replay',
      audioDemoPlaying: 'Playing sync...',
      blackboardBtn: 'Blackboard (B)',
      paperBtn: 'Light Paper (B)',
      paperLabels: {
        cornell: 'Cornell',
        math: 'Math Grid',
        ruled: 'Ruled',
        isometric: '3D Grid',
        dots: 'Dots',
      },
      prompts: [
        { id: 'shape', label: '1. Draw a circle & hold 0.4s' },
        { id: 'highlight', label: '2. Highlight across ink' },
        { id: 'laser', label: '3. Point with fading Laser' },
        { id: 'blackboard', label: '4. Press B for Blackboard' },
      ],
      snapToast: {
        circle: 'Snapped to Circle',
        ellipse: 'Snapped to Ellipse',
        rect: 'Snapped to Rectangle',
        triangle: 'Snapped to Triangle',
        line: 'Snapped to Straight Line',
      },
      hintShape: 'Tip: Draw a straight line, triangle, rectangle, or circle and pause for 0.4s to snap it cleanly.',
      hintHighlight: 'Tip: Sweep directly over handwriting. Highlighter ink automatically renders underneath strokes.',
      hintLaser: 'Tip: Guide attention during live explanations; the red trail fades smoothly in 1 second.',
      hintEraser: 'Tip: Drag across any stroke to slice out the touched segment. Toggle Pencil-Only to keep final ink intact.',
      hintDefault: 'Write with a stylus, mouse, or trackpad. Press B anytime to switch to Blackboard Mode.',
      statStrokes: 'Strokes',
      statPaper: 'Paper',
      statMode: 'Mode',
      modeLight: 'Light Paper',
      modeDark: 'Blackboard',
      canvasAria: 'Browser tool simulation canvas for Swift note S',
      footerNote: 'Sample handwriting is exported from the author’s actual vector glyph bank.',
    },
    personas: {
      title: 'Designed for focused study and live instruction.',
      lead: 'Whether taking lecture notes, reviewing dense academic papers, or presenting live over Zoom, the workspace stays quiet and immediate.',
      cards: [
        {
          id: 'student',
          audience: 'Students & Undergrads',
          title: 'Structured note-taking and effortless lecture review.',
          summary:
            'Cornell, math grids, and ruled sheets stay crisp at every zoom level. Record lecture audio directly inside your notebook so tapping any stroke replays what was explained at that moment.',
          highlights: [
            'Highlighter ink automatically sits beneath strokes to preserve contrast',
            'Pause briefly at the end of a line or circle to snap clean geometry',
            'Synchronize recorded lecture timestamps straight to your handwriting',
          ],
          shortcutHint: 'Audio Sync: Ctrl + Shift + R',
        },
        {
          id: 'researcher',
          audience: 'Researchers & Graduate Readers',
          title: 'Navigate 1,300+ page textbooks without waiting.',
          summary:
            'Read primary literature alongside your Cornell notes in Split-View. Jump through PDF outlines, copy clean text excerpts, and typeset Offline LaTeX formulas without internet access.',
          highlights: [
            'Heavy reference textbooks open immediately with bounded RAM usage',
            'Independent Split-View panes for separate scrolling and zoom control',
            'Offline LaTeX ($...$) boxes editable anytime with a double-click',
          ],
          shortcutHint: 'Split-View: Ctrl + \\',
        },
        {
          id: 'teacher',
          audience: 'Online Lecturers (Zoom / Meet / Teams)',
          title: 'High-clarity Blackboard teaching and clean printed handouts.',
          summary:
            'Switch from daylight paper to a chalk-on-slate Blackboard with one press of B. Direct student focus with the Laser Pointer, drop 3D solids with dashed hidden edges, and print white handouts.',
          highlights: [
            'Color-preserving Blackboard reduces eye strain during evening classes',
            'Fading Laser Pointer trail and Spotlight focus attention on screen share',
            'Magnetic 15° Pro Ruler paired with 14 parametric STEM & 3D shapes',
          ],
          shortcutHint: 'Blackboard: B · Laser: P · Print white: Ctrl + P',
        },
      ],
    },
    story: {
      title: 'A connected workflow from morning lecture to evening class.',
      lead: 'Scroll through three everyday scenes: lecture capture, deep textbook reading, and live online instruction.',
      acts: [
        {
          timeLabel: '07:30 · Lecture Hall',
          title: 'Capture fast notes with audio linked to each stroke.',
          desc: 'Cusp-preserving stabilization smooths tremor while keeping letter corners sharp. During review, recorded strokes illuminate softly in sync with playback.',
          badge: 'Recording · Synced to ink',
        },
        {
          timeLabel: '14:00 · Library',
          title: '1,300-page textbook on the left, Cornell notes & LaTeX on the right.',
          desc: 'Split-View (Ctrl+\\) keeps reference PDFs and study sheets independent. Browse outlines, copy quotes, typeset offline LaTeX, and search accented or unaccented Vietnamese.',
          badge: 'Split-View · PDF & Cornell',
        },
        {
          timeLabel: '20:00 · Live Class',
          title: 'Switch to Blackboard with B, guide eyes with Laser & 3D diagrams.',
          desc: 'High-contrast chalk ink reads clearly over video calls. Pair the -30.0° magnetic Pro Ruler with 3D cubes and pyramids featuring automatic dashed hidden edges.',
          badge: 'Blackboard · Laser & 3D',
        },
      ],
      audioPillLabel: 'Physics Lecture · 14:22',
      splitPillLabel: 'Textbook 2/4 · Offline LaTeX',
      laserPillLabel: 'Live Blackboard Presentation',
      insetCaption: 'Pro Ruler snapped to -30.0° on Isometric 3D',
    },
    tools: {
      title: 'Native tool panels captured 1:1 from the desktop app.',
      lead: 'Every control is compact and immediately reachable without nested menus. Select any item below to inspect real captures from SwiftNoteS.exe.',
      items: [
        {
          id: 'pen-rgba',
          tabLabel: 'Brushes & Colors',
          benefitTag: '5 brushes & saved palette',
          title: 'Customize your ink palette and recolor existing notes',
          description:
            'Switch effortlessly between Pen, textured Pencil, 40° Calligraphy, and two Highlighters. Save favorite swatches and recolor selected handwritten groups in a single Undo step.',
          bullets: [
            'Non-linear thickness slider tuned for fine notes and bold headings',
            'Up to 10 quick pen slots switched immediately with keys 1 through 0',
            'Shared saved color swatches across handwritten ink and text boxes',
          ],
          image: './assets/popovers/popover-pen-rgba.png',
          alt: 'Actual SwiftNoteS.exe brush and custom color picker popover',
        },
        {
          id: 'shapes-3d',
          tabLabel: '14 STEM & 3D Shapes',
          benefitTag: 'Automatic dashed hidden edges',
          title: 'Insert clean axes, polygons, and 3D solids effortlessly',
          description:
            'Add 2D coordinate axes, cubes, and pyramids featuring automatic dashed hidden edges and interactive depth handles, built for Mathematics, Physics, and Engineering.',
          bullets: [
            'Hidden rear edges automatically render as crisp dashed lines',
            'Click outside a new shape to exit selection and keep writing',
            'Slice individual shape edges cleanly with the Segment Eraser',
          ],
          image: './assets/popovers/popover-shapes-3d.png',
          alt: 'Actual SwiftNoteS.exe 14 STEM and 3D shapes palette popover',
        },
        {
          id: 'gamma',
          tabLabel: 'Pen Pressure Feel',
          benefitTag: 'Tuned for any stylus',
          title: 'Match ink response to your natural writing pressure',
          description:
            'Calibrate Surface, Wacom, Huion, or XP-Pen styluses on a live pressure curve, adjust Hold-to-Shape dwell timing, and enable optional zig-zag Scribble-to-Erase.',
          bullets: [
            'Live pressure graph previews stroke weight response immediately',
            'Stabilizer reduces hand wobble while keeping sharp letter corners',
            'Configurable dwell timing for automatic Hold-to-Shape snapping',
          ],
          image: './assets/popovers/modal-settings-gamma.png',
          alt: 'Actual SwiftNoteS.exe pen pressure curve settings modal',
        },
        {
          id: 'paper',
          tabLabel: '7 Paper Templates',
          benefitTag: 'Vector crispness up to 800%',
          title: 'Blank, Ruled, Math Grid, Cornell, Isometric 3D, and Music',
          description:
            'Select the template that fits your subject. Procedural vector lines stay razor-sharp at deep zoom and adapt comfortably inside Blackboard Mode.',
          bullets: [
            'Adjustable line spacing matched to your handwriting size',
            'Apply changes to the current sheet or the entire notebook',
            'Automatic contrast softening inside Blackboard Mode',
          ],
          image: './assets/popovers/popover-paper-templates.png',
          alt: 'Actual SwiftNoteS.exe paper template selector popover',
        },
        {
          id: 'eraser',
          tabLabel: 'Smart Eraser',
          benefitTag: 'Segment split & Pencil-Only',
          title: 'Clean up graphite sketches while keeping inked notes safe',
          description:
            'Erase whole strokes or slice precisely through segments in three sizes. Enable Pencil-Only mode to remove rough construction lines without disturbing inked notes.',
          bullets: [
            'Back to Pen switches straight back to writing on pen-up',
            'Pencil-Only protects pen, calligraphy, and highlighter strokes',
            'Every erase action commits as a single clean Undo step',
          ],
          image: './assets/popovers/popover-eraser-smart.png',
          alt: 'Actual SwiftNoteS.exe smart eraser settings popover',
        },
        {
          id: 'vault-e2ee',
          tabLabel: 'Cloud Vault & Privacy',
          benefitTag: 'Conflict-safe OneDrive / Drive',
          title: 'Sync across devices safely and lock private notebooks offline',
          description:
            'Point your notebook vault to OneDrive, Google Drive, or Syncthing. Conflict-safe saving prevents silent overwrites across PCs, with optional offline password encryption.',
          bullets: [
            'One-click shortcuts for existing OneDrive or Google Drive folders',
            'Automatic safe copy if another PC updated the notebook first',
            'Optional zero-knowledge encryption with recovery key for private notes',
          ],
          image: './assets/popovers/modal-settings-vault-e2ee.png',
          alt: 'Actual SwiftNoteS.exe cloud vault and security settings modal',
        },
      ],
    },
    loupe: {
      title: 'Vector precision that holds at 800% zoom.',
      lead: 'Move the optical loupe over the equation and circuit curve below to compare native vector ink in Swift note S against ordinary pixel-upscaled notes.',
      vectorLabel: 'SNS Vector · Sharp at every scale',
      rasterLabel: 'Raster pixels · Blurs when zoomed',
      hint: 'Move your cursor or drag across the lens to inspect 800% clarity.',
    },
    precision: {
      title: '3D drafting ruler & one-handed pen tablet shortcuts.',
      lead: 'Keep your stylus on your Wacom, Huion, or Surface display while your free hand switches tools immediately.',
      imageAlt: 'Actual SwiftNoteS.exe Isometric 3D grid with four brushes, 3D solids, and Pro Ruler rotated to -30.0 degrees',
      imageCaption: 'Actual capture: Cube3D, Pyramid3D, and magnetic Pro Ruler snapped to -30.0° on Isometric 3D paper.',
      filterAll: 'All',
      filterInk: 'Write & Draw',
      filterStudy: 'Teach & Read',
      filterFile: 'Print & Save',
      shortcutHint: 'Filter by task or press any key directly on your keyboard to inspect its binding.',
      shortcuts: [
        { keys: 'I', action: 'Pen Tool', detail: 'Return to writing with 10 quick color slots (1 through 0) and Hold-to-Shape.', category: 'ink' },
        { keys: 'E', action: 'Eraser', detail: 'Slice segments or remove full strokes. Press again to toggle Pencil-Only.', category: 'ink' },
        { keys: 'S', action: 'Box Select', detail: 'Select handwriting, shapes, and images to move, scale, or recolor.', category: 'ink' },
        { keys: 'L', action: 'Lasso Select', detail: 'Circle freeform selections cleanly to duplicate, move, or reorganize notes.', category: 'ink' },
        { keys: 'G', action: '14 STEM & 3D Shapes', detail: 'Open the quick picker for axes, cubes, and pyramids with dashed edges.', category: 'ink' },
        { keys: 'T', action: 'Text & LaTeX', detail: 'Type crisp Unicode text with Vietnamese IME and live offline $...$ math.', category: 'study' },
        { keys: 'V', action: 'Vertical Spacer', detail: 'Shift all content below down in one drag to make room mid-lecture.', category: 'study' },
        { keys: 'R', action: 'Pro Ruler & Protractor', detail: 'Magnetic straightedge with 15° Shift snap aligned to Isometric grids.', category: 'study' },
        { keys: 'P', action: 'Laser Pointer', detail: 'Toggle between fading trail and dim-surround spotlight for live classes.', category: 'study' },
        { keys: 'B', action: 'Blackboard Mode', detail: 'Flip paper and ink between daylight and chalk-on-slate instantaneously.', category: 'study' },
        { keys: 'Tab', action: 'Focus Mode', detail: 'Hide toolbars immediately so only your open page fills the screen.', category: 'study' },
        { keys: 'F6', action: 'Keyboard Toolbar Nav', detail: 'Navigate every toolbar control cleanly with keyboard focus rings.', category: 'file' },
        { keys: 'Ctrl+\\', action: 'Split-View', detail: 'Place a textbook PDF beside your notes with independent scroll and zoom.', category: 'study' },
        { keys: 'Ctrl+P', action: 'Print Clean White', detail: 'Print ink-saving white handouts even while presenting in Blackboard Mode.', category: 'file' },
        { keys: 'Ctrl+Shift+E', action: 'Export Vector PDF', detail: 'Export searchable vector PDF handouts with original textbook text intact.', category: 'file' },
        { keys: 'Ctrl+Shift+R', action: 'Audio Sync Record', detail: 'Record lecture audio inside the notebook synced to every pen stroke.', category: 'file' },
      ],
    },
    architecture: {
      title: 'Engineered for quiet laptops and full-day battery life.',
      lead: 'Instead of bundling a heavy background web browser, Swift note S is compiled natively for Windows and Linux to keep installer size minimal, cold starts immediate, and battery drain negligible.',
      engineBadge: 'Native Engine · Rust + C++20 GPU (Direct2D / Vulkan)',
      blockCaption: 'Proportional footprint: 1 block for Swift note S (1.6 MB) versus ~120 blocks for typical web-wrapped apps (~200+ MB).',
      pillars: [
        {
          title: '1.6 MB installer, ready in seconds',
          tag: 'No bundled browser runtime',
          detail: 'The complete Windows setup package is just 1.6 MB with zero external DLL dependencies, downloading smoothly even on crowded campus Wi-Fi.',
        },
        {
          title: '0.0% idle CPU when you pause',
          tag: 'All-day lecture battery',
          detail: 'The moment you lift your pen to listen or read, Swift note S enters an idle wait state with zero background timers spinning laptop fans.',
        },
        {
          title: 'Bounded memory across 1,300+ page books',
          tag: 'On-demand page rendering',
          detail: 'Only visible viewport regions are cached on GPU, leaving ample headroom for video calls and research tabs on thin student laptops.',
        },
      ],
      compareTitle: 'Measured desktop footprint',
      compareNote: 'Reference range shown for typical browser-wrapped (Electron) desktop note apps.',
      metrics: [
        {
          label: 'Windows installer size',
          snsValue: '1.6 MB',
          electronValue: '180–320 MB',
          snsWidthPct: 4,
          electronWidthPct: 100,
        },
        {
          label: 'CPU while pausing to read or listen',
          snsValue: '0.0%',
          electronValue: '1–4%',
          snsWidthPct: 2,
          electronWidthPct: 76,
        },
        {
          label: 'Memory for 1,300+ page PDFs',
          snsValue: '≤ 80 MB',
          electronValue: '400–1,200 MB',
          snsWidthPct: 12,
          electronWidthPct: 92,
        },
        {
          label: 'Ink shift when lifting the pen',
          snsValue: '0.00 px',
          electronValue: '1–3 px',
          snsWidthPct: 2,
          electronWidthPct: 68,
        },
      ],
      calmTitle: 'Identical ink geometry before and after pen-up',
      calmBody:
        'Live wet ink and committed dry strokes share identical curve math and transforms, eliminating jarring pen-up shifts at any zoom.',
    },
    format: {
      title: 'Long-term ownership in an open .swnote container.',
      lead: 'Every .swnote notebook is a standard ZIP-compatible archive. Back up your study library on any drive and reopen it offline years from now without vendor lock-in.',
      archiveEntries: [
        { path: 'mimetype', mode: 'Header', desc: 'Identifies the open Swift note S notebook container.' },
        { path: 'manifest.json', mode: 'Index', desc: 'Page ordering, titles, and audio timestamp links.' },
        { path: 'pages/p_<id>.snpage', mode: 'Ink', desc: 'Vector stroke coordinates, pressure, 3D shapes, and LaTeX.' },
        { path: 'assets/pdf/<sha256>.pdf', mode: 'Original PDF', desc: 'Stores source textbooks verbatim with searchable text intact.' },
        { path: 'assets/audio/<sha256>.wav', mode: 'Audio', desc: 'Optional lecture recording tied to stroke timestamps.' },
        { path: 'crypto_header.json', mode: 'Optional', desc: 'Present only when you choose to password-lock a private notebook.' },
      ],
      matrixTitle: 'Supported file formats',
      colFormat: 'Format',
      colOpen: 'Open',
      colSave: 'Save / Export',
      colDrop: 'Drag & Drop',
      colNotes: 'Capabilities',
      rows: [
        { ext: '.swnote', open: 'Yes', save: 'Yes', drop: 'Open tab', notes: 'Native open archive with ink, PDFs, audio & optional password lock' },
        { ext: '.pdf', open: 'Yes', save: 'Yes', drop: 'Open tab', notes: '1,300+ page reader, clean white printing & sharp vector export' },
        { ext: '.xopp', open: 'Yes', save: 'Yes', drop: 'Open tab', notes: 'Bidirectional multi-page import and export with Xournal++' },
        { ext: '.png / .jpg / .webp', open: 'Yes', save: '.png', drop: 'Insert', notes: 'Paste problem screenshots (Ctrl+V), rotate, and crop cleanly' },
      ],
    },
    compareFaq: {
      title: 'How Swift note S compares & Frequently Asked Questions',
      lead: 'Evaluating alternatives to Scrble Ink, Xournal++, OneNote, or Goodnotes on Windows? Read our honest side-by-side guides below.',
      ctaLabel: 'Read comparison guide',
      cards: [
        {
          href: './vs-scrble-ink.html',
          badge: 'Scrble Ink Alternative',
          title: 'Swift note S vs Scrble Ink',
          summary:
            'Built with the familiar floating pen simplicity on Windows 10/11 — free for study, adding 1,300+ page PDF Split-View, Offline LaTeX, Audio Sync, 3D solids, and Linux support.',
        },
        {
          href: './vs-xournalpp.html',
          badge: '.xopp Compatible',
          title: 'Swift note S vs Xournal++',
          summary:
            'Open and save multi-page .xopp notebooks directly while enjoying a 1.6 MB native Windows Direct2D 1.3 build, zero-setup Offline LaTeX, and Non-Destructive Blackboard Mode.',
        },
        {
          href: './vs-onenote-goodnotes.html',
          badge: 'Fixed Pages & 100% Offline',
          title: 'Swift note S vs OneNote & Goodnotes',
          summary:
            'Print A4/PDF handouts with Ctrl+P without ever slicing equations in half, avoid heavy browser wrappers, and keep full offline ownership with zero subscription.',
        },
      ],
      faqTitle: 'Frequently Asked Questions',
      faqs: [
        {
          question: 'How does Swift note S compare to Scrble Ink and Xournal++?',
          answer:
            'Swift note S is free for learning and teaching (PolyForm NC 1.0.0), built natively in Rust + C++20 Direct2D 1.3 on Windows (1.6 MB installer), and adds 1,300+ page PDF Split-View, Offline LaTeX ($...$), Audio Sync-to-Ink, 14 STEM & 3D shapes with hidden edges, and direct .xopp compatibility.',
        },
        {
          question: 'Can I open existing Xournal++ .xopp notebooks and large PDF textbooks?',
          answer:
            'Yes. Drag and drop .xopp files straight into Swift note S to view, edit, or export back to .xopp. Textbooks over 1,300 pages open immediately under an 80 MB bounded cache and export cleanly to searchable Vector PDF.',
        },
        {
          question: 'Does it work with Surface Pen, Wacom, Huion, and XP-Pen tablets?',
          answer:
            'Yes. On Windows 10/11 it reads raw 240Hz+ stylus pressure and tilt packets with customizable Gamma response curves and cusp-preserving stabilization across Surface, Wacom, Huion, and XP-Pen hardware.',
        },
        {
          question: 'How is it suited for online teaching on Zoom, Google Meet, or Microsoft Teams?',
          answer:
            'Press B to switch to eye-friendly Blackboard Mode, guide students with the fading Laser Pointer (P), insert 3D pyramids and cubes with automatic dashed edges, and print clean white handouts anytime via Ctrl+P.',
        },
        {
          question: 'Is Swift note S free and 100% offline?',
          answer:
            'Yes. It is free for personal, academic, and noncommercial teaching use, stores notebooks locally in open .swnote ZIP archives, and requires no account, login, or cloud subscription.',
        },
        {
          question: 'Why does Windows SmartScreen appear on first launch?',
          answer:
            'Because Swift note S is a free independent open-source project without a paid Authenticode certificate. Click More info → Run anyway, and verify the public SHA-256 checksum published with every GitHub Actions release.',
        },
      ],
    },
    download: {
      title: 'Download Swift note S',
      lead: 'Free for students, researchers, educators, and personal noncommercial use (PolyForm NC 1.0.0). No account, no subscription, zero telemetry.',
      recommended: 'Recommended',
      latestTagLabel: 'Latest release:',
      packages: [
        {
          id: 'win-setup',
          os: 'Windows 10 / 11 · x64',
          name: 'Standard Setup (.exe)',
          size: '1.6 MB',
          desc: 'Compressed per-user installer with no Admin prompt, Start Menu shortcuts, .swnote association, and SHA-256 verified update checks.',
          cta: 'Download .exe',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'win64-setup.exe',
        },
        {
          id: 'win-zip',
          os: 'Windows 10 / 11 · x64',
          name: 'Portable Archive (.zip)',
          size: '2.2 MB',
          desc: 'Contains the standalone SwiftNoteS.exe executable ready to extract and run directly from any folder or USB drive.',
          cta: 'Download .zip',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'win64.zip',
        },
        {
          id: 'linux-deb',
          os: 'Ubuntu / Zorin / Debian · x64',
          name: 'Debian Package (.deb)',
          size: '3.1 MB',
          desc: 'Automatically installs required libraries, registers the desktop launcher, and associates .swnote files.',
          cta: 'Download .deb',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'amd64.deb',
        },
        {
          id: 'linux-tar',
          os: 'Linux Universal · x64',
          name: 'Portable Archive (.tar.gz)',
          size: '4.0 MB',
          desc: 'For Fedora, Arch, openSUSE, or manual folder installations.',
          cta: 'Download .tar.gz',
          fallbackUrl: 'https://github.com/nguyennguyenplus-source/swiftnotes/releases/latest',
          assetPattern: 'linux-x64.tar.gz',
        },
      ],
      smartscreenTitle: 'Windows SmartScreen & SHA-256 Verification',
      smartscreenBody:
        'Because Swift note S is a free independent project without a paid Microsoft signing certificate, Windows may display “Windows protected your PC” on first launch. Click More info → Run anyway. Every release is compiled publicly on GitHub Actions with matching SHA-256 checksums.',
      copyBtn: 'Copy verify command',
      copiedBtn: 'Copied',
      allReleasesLink: 'All GitHub Releases',
      shaLink: 'Checksums & build logs',
      changelogTitle: 'Recent updates',
      fullChangelogLink: 'Full changelog',
      releases: [
        {
          version: 'v0.9.11',
          date: '2026-12-26',
          summary: 'Smoother scrolling through dense notebooks and textbooks',
          points: [
            'Dry-page GPU caching keeps pages dense with strokes, shapes, and images scrolling smoothly.',
            'Viewport-culled paper lines maintain steady frame pacing across high-DPI displays.',
          ],
        },
        {
          version: 'v0.9.10',
          date: '2026-12-06',
          summary: 'Image picker dialog & viewport-centered pasting',
          points: [
            'Added Ctrl + Shift + I image import supporting PNG, JPG, WebP, BMP, and GIF.',
            'Panning empty background with the Pen preserves active object selections.',
          ],
        },
        {
          version: 'v0.9.9',
          date: '2026-12-06',
          summary: 'Refined wheel glide and steady canvas panning',
          points: [
            'Immediate frame-1 scroll response settling gently across both main canvas and Split-View.',
            'Velocity damping prevents sudden jumps on high-refresh-rate displays.',
          ],
        },
        {
          version: 'v0.9.8',
          date: '2026-12-04',
          summary: 'Built-in update checks & sharper dark PDF reading',
          points: [
            'SHA-256 verified Windows auto-update check plus complete Vietnamese localization.',
            'Crisp dark PDF rendering up to 800% zoom.',
          ],
        },
        {
          version: 'v0.9.7',
          date: '2026-12-03',
          summary: 'Multi-Tab, clean white printing & custom ink recoloring',
          points: [
            'Up to 12 open tabs plus Ctrl + P white handouts even from Blackboard Mode.',
            'Minimal 14-shape 3D picker and custom color bar for selected handwriting.',
          ],
        },
      ],
    },
    footer: {
      tagline: 'Native handwriting, PDF study, and online teaching workspace for Windows & Linux.',
      license: 'PolyForm Noncommercial 1.0.0. Free for personal, academic, and noncommercial teaching use.',
      sourceCode: 'Source Code',
      issues: 'Issues & Feedback',
      security: 'Security',
      changelog: 'Changelog',
      scopeNote: 'Windows 10/11 (x64) and Linux (x64). macOS, iPadOS, and Android are not currently supported.',
    },
  },
};

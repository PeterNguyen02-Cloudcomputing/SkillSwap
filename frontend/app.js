(() => {
  const API_BASE = '/api';

  const state = {
    view: 'feed',
    token: localStorage.getItem('skillswap_sid') || '',
    user: null,
    categories: [],
    feed: {
      page: 1,
      q: '',
      category_id: '',
      free_only: false,
      bookmarked_only: false,
      offers: [],
    },
    bookmarks: new Set(),
    dashboard: {
      pending_requests: [],
      contracts: [],
      statusFilter: 'ALL',
    },
    notifications: [],
    autoOpenedReviewOnce: false,
  };

  // ---------- Helpers ----------
  const $ = (sel) => document.querySelector(sel);
  const $$ = (sel) => Array.from(document.querySelectorAll(sel));

  function escapeHtml(str) {
    return String(str ?? '')
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  function getInitials(name) {
    const parts = String(name || 'SV').trim().split(/\s+/);
    if (parts.length === 1) return parts[0].slice(0, 2).toUpperCase();
    return (parts[0][0] + parts[parts.length - 1][0]).toUpperCase();
  }

  function formatDate(raw) {
    if (!raw) return '—';
    return String(raw).replace('T', ' ').slice(0, 16);
  }

  function bookmarkKey(sid) {
    return `skillswap_bookmarks_${sid}`;
  }

  function loadBookmarksForUser(sid) {
    if (!sid) {
      state.bookmarks = new Set();
      return;
    }
    try {
      const saved = JSON.parse(localStorage.getItem(bookmarkKey(sid)) || '[]');
      state.bookmarks = new Set(saved.map(Number));
    } catch {
      state.bookmarks = new Set();
    }
  }

  function saveBookmarksForUser() {
    if (!state.user?.student_id) return;
    localStorage.setItem(
      bookmarkKey(state.user.student_id),
      JSON.stringify(Array.from(state.bookmarks))
    );
  }

  function showToast(message, type = 'info') {
    const container = $('#toastContainer');
    const el = document.createElement('div');
    el.className = `toast ${type === 'success' ? 'is-success' : type === 'error' ? 'is-error' : ''}`;
    el.textContent = message;
    container.appendChild(el);
    setTimeout(() => {
      el.style.opacity = '0';
      el.style.transition = 'opacity 0.25s ease';
      setTimeout(() => el.remove(), 260);
    }, 3600);
  }

  async function apiFetch(path, options = {}) {
    const headers = { ...(options.headers || {}) };
    if (options.body && !headers['Content-Type']) {
      headers['Content-Type'] = 'application/json';
    }
    if (state.token) {
      headers['Authorization'] = `Bearer ${state.token}`;
    }

    const resp = await fetch(`${API_BASE}${path}`, {
      ...options,
      headers,
      credentials: 'same-origin',
    });

    const text = await resp.text();
    let data = {};
    try {
      data = text ? JSON.parse(text) : {};
    } catch {
      data = { error: text || `HTTP ${resp.status}` };
    }

    if (!resp.ok) {
      if (resp.status === 401 && state.token) {
        clearSession(false);
      }
      const err = new Error(data.error || `Lỗi máy chủ (${resp.status})`);
      err.status = resp.status;
      err.data = data;
      throw err;
    }
    return data;
  }

  function clearSession(notify = true) {
    state.token = '';
    state.user = null;
    state.bookmarks = new Set();
    state.dashboard.pending_requests = [];
    state.dashboard.contracts = [];
    state.notifications = [];
    state.autoOpenedReviewOnce = false;
    localStorage.removeItem('skillswap_sid');
    renderAuthHeader();
    renderAlerts();
    renderFeed();
    renderDashboard();
    renderCreateOfferView();
    renderNotifications();
    if (notify) showToast('Đã đăng xuất', 'info');
  }

  // ---------- Theme ----------
  function initTheme() {
    const saved = localStorage.getItem('skillswap_theme') || 'light';
    applyTheme(saved);
    $('#themeToggleBtn').addEventListener('click', () => {
      const next = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark';
      localStorage.setItem('skillswap_theme', next);
      applyTheme(next);
    });
  }

  function applyTheme(theme) {
    document.documentElement.dataset.theme = theme;
    $('#themeIcon').textContent = theme === 'dark' ? '☀️' : '🌙';
  }

  // ---------- Navigation ----------
  function switchView(viewName) {
    state.view = viewName;
    $$('.nav-tab').forEach((btn) => {
      btn.classList.toggle('is-active', btn.dataset.view === viewName);
    });
    $$('.view').forEach((sec) => {
      sec.classList.toggle('is-active', sec.id === `view-${viewName}`);
    });

    if (viewName === 'feed') {
      loadFeed();
    } else if (viewName === 'dashboard' && state.user) {
      loadDashboard();
    } else if (viewName === 'create') {
      renderCreateOfferView();
    } else if (viewName === 'notifications' && state.user) {
      loadNotifications();
    }
  }

  // ---------- Render Header & Alerts ----------
  function renderAuthHeader() {
    const u = state.user;
    $('#guestActions').classList.toggle('is-hidden', Boolean(u));
    $('#userPanel').classList.toggle('is-hidden', !u);
    $('#bookmarkedFilterWrap').classList.toggle('is-hidden', !u);

    if (!u) {
      $('#navPendingBadge').classList.add('is-hidden');
      $('#navNotifBadge').classList.add('is-hidden');
      return;
    }

    $('#navTokenCount').textContent = u.token;
    $('#navRepScore').textContent = Number(u.reputation || 0).toFixed(1);
    $('#navEliteBadge').classList.toggle('is-hidden', !u.is_elite);
    $('#navAvatar').textContent = getInitials(u.full_name);
    $('#navUserName').textContent = u.full_name;
    $('#navUserChip').title = `${u.full_name} (${u.student_id})`;

    const unread = Number(u.unread_notifications || 0);
    const notifBadge = $('#navNotifBadge');
    notifBadge.textContent = unread;
    notifBadge.classList.toggle('is-hidden', unread <= 0);

    const pendingCount = state.dashboard.pending_requests.length;
    const pendingBadge = $('#navPendingBadge');
    pendingBadge.textContent = pendingCount;
    pendingBadge.classList.toggle('is-hidden', pendingCount <= 0);
  }

  function renderAlerts() {
    const stack = $('#alertStack');
    stack.innerHTML = '';
    const u = state.user;
    if (!u) return;

    const pendingReviews = u.mandatory_reviews || [];

    if (u.review_debt) {
      const banner = document.createElement('div');
      banner.className = 'alert-banner is-danger';
      banner.innerHTML = `
        <div>
          <strong>⚠️ Tài khoản đang có Nợ đánh giá (Review_Debt)</strong>
          <p>Bạn đã quá hạn 48 giờ chấm điểm cho khế ước cũ. Chức năng tìm lớp mới đang tạm khóa cho đến khi hoàn tất đánh giá.</p>
        </div>
        ${
          pendingReviews.length > 0
            ? `<button type="button" class="btn btn-primary btn-sm" id="bannerReviewBtn">Đánh giá ngay (${pendingReviews.length})</button>`
            : ''
        }
      `;
      stack.appendChild(banner);
    } else if (pendingReviews.length > 0) {
      const banner = document.createElement('div');
      banner.className = 'alert-banner is-warning';
      banner.innerHTML = `
        <div>
          <strong>⏰ Bạn có ${pendingReviews.length} khế ước đang chờ đánh giá mù kép</strong>
          <p>Hoàn thành trước hạn 48 giờ để tránh bị trừ -1 Reputation và khóa tài khoản.</p>
        </div>
        <button type="button" class="btn btn-primary btn-sm" id="bannerReviewBtn">Chấm điểm ngay</button>
      `;
      stack.appendChild(banner);
    }

    const btn = $('#bannerReviewBtn');
    if (btn && pendingReviews.length > 0) {
      btn.addEventListener('click', () => openReviewModal(pendingReviews[0]));
    }
  }

  // ---------- Load User & Categories ----------
  async function loadCategories() {
    try {
      const data = await apiFetch('/categories');
      state.categories = data.categories || [];
      const filterSelect = $('#categoryFilter');
      const offerSelect = $('#offerCategory');
      const prevFilter = filterSelect.value;
      const prevOffer = offerSelect.value;

      filterSelect.innerHTML = '<option value="">Tất cả danh mục</option>';
      offerSelect.innerHTML = '<option value="">-- Chọn danh mục --</option>';

      state.categories.forEach((c) => {
        const opt1 = document.createElement('option');
        opt1.value = c.category_id;
        opt1.textContent = c.category_name;
        filterSelect.appendChild(opt1);

        const opt2 = document.createElement('option');
        opt2.value = c.category_id;
        opt2.textContent = c.category_name;
        offerSelect.appendChild(opt2);
      });

      filterSelect.value = prevFilter;
      offerSelect.value = prevOffer;
    } catch (err) {
      showToast(`Không tải được danh mục: ${err.message}`, 'error');
    }
  }

  async function refreshMe(openReviewIfNeeded = false) {
    if (!state.token) {
      state.user = null;
      renderAuthHeader();
      renderAlerts();
      return;
    }
    try {
      const me = await apiFetch('/me');
      state.user = me;
      loadBookmarksForUser(me.student_id);
      renderAuthHeader();
      renderAlerts();
      renderCreateOfferView();

      if (
        openReviewIfNeeded &&
        !state.autoOpenedReviewOnce &&
        Array.isArray(me.mandatory_reviews) &&
        me.mandatory_reviews.length > 0
      ) {
        state.autoOpenedReviewOnce = true;
        openReviewModal(me.mandatory_reviews[0]);
      }
    } catch {
      clearSession(false);
    }
  }

  // ---------- View 1: Feed ----------
  async function loadFeed() {
    const grid = $('#offerGrid');
    grid.innerHTML = '<div class="empty-state"><p>Đang tải danh sách lớp...</p></div>';

    const params = new URLSearchParams();
    params.set('page', String(state.feed.page));
    if (state.feed.category_id) params.set('category_id', state.feed.category_id);
    if (state.feed.q) params.set('q', state.feed.q);
    if (state.feed.free_only) params.set('free_only', '1');

    try {
      const data = await apiFetch(`/feed?${params.toString()}`);
      state.feed.offers = data.offers || [];
      renderFeed();
    } catch (err) {
      grid.innerHTML = `
        <div class="empty-state">
          <div class="empty-icon">⚠️</div>
          <h3>Không kết nối được tới máy chủ Backend</h3>
          <p>${escapeHtml(err.message)}</p>
          <button type="button" class="btn btn-primary" id="retryFeedBtn">Thử lại</button>
        </div>
      `;
      $('#retryFeedBtn')?.addEventListener('click', loadFeed);
    }
  }

  function renderFeed() {
    const grid = $('#offerGrid');
    let list = state.feed.offers || [];

    if (state.feed.bookmarked_only && state.user) {
      list = list.filter((o) => state.bookmarks.has(Number(o.offer_id)));
    }

    $('#pageIndicator').textContent = `Trang ${state.feed.page}`;
    $('#prevPageBtn').disabled = state.feed.page <= 1;
    $('#nextPageBtn').disabled = (state.feed.offers || []).length < 10;

    $('#feedMetaText').textContent = `Hiển thị ${list.length} lớp đang mở (trang ${state.feed.page})`;

    if (list.length === 0) {
      grid.innerHTML = `
        <div class="empty-state" style="grid-column: 1 / -1;">
          <div class="empty-icon">🔍</div>
          <h3>Không tìm thấy lớp học phù hợp</h3>
          <p>Hãy thử đổi từ khóa, bỏ bớt bộ lọc hoặc tự đăng một lớp dạy mới!</p>
        </div>
      `;
      return;
    }

    grid.innerHTML = list
      .map((o) => {
        const isOwn = state.user && state.user.student_id === o.mentor_id;
        const isSaved = state.bookmarks.has(Number(o.offer_id));
        const isFree = Number(o.price) === 0;

        return `
          <article class="offer-card">
            <div class="offer-top">
              <span class="tag tag-category">${escapeHtml(o.category_name)}</span>
              <span class="tag ${isFree ? 'tag-free' : 'tag-paid'}">
                ${isFree ? '0 Token • Miễn phí' : '1 Token'}
              </span>
            </div>

            <h3 class="offer-title">${escapeHtml(o.subject_name)}</h3>
            <p class="offer-desc">${escapeHtml(o.description || 'Chưa có mô tả chi tiết cho lớp này.')}</p>

            <div class="offer-meta">
              <span>⏱ Thời lượng: <strong>${escapeHtml(o.duration_days)} ngày</strong></span>
              <span>📅 Đăng lúc: ${escapeHtml(formatDate(o.created_at))}</span>
            </div>

            <div class="mentor-row">
              <div class="mentor-info">
                <span class="avatar-sm">${escapeHtml(getInitials(o.mentor_name))}</span>
                <div>
                  <div class="mentor-name">
                    <span>${escapeHtml(o.mentor_name)}</span>
                    ${o.is_elite ? '<span class="elite-chip">ELITE</span>' : ''}
                  </div>
                  <div class="mentor-sub">
                    MSSV: ${escapeHtml(o.mentor_id)} • ⭐ ${Number(o.reputation || 0).toFixed(1)} Uy tín
                  </div>
                </div>
              </div>

              <div class="offer-actions">
                <button
                  type="button"
                  class="btn btn-sm btn-bookmark ${isSaved ? 'is-saved' : ''}"
                  data-bookmark-id="${o.offer_id}"
                  title="${isSaved ? 'Bỏ lưu bài đăng' : 'Lưu bài đăng'}"
                >
                  ${isSaved ? '★ Đã lưu' : '☆ Lưu'}
                </button>
                ${
                  isOwn
                    ? '<span class="tag tag-category">Lớp của bạn</span>'
                    : `<button type="button" class="btn btn-primary btn-sm" data-request-id="${o.offer_id}">Need Matching</button>`
                }
              </div>
            </div>
          </article>
        `;
      })
      .join('');
  }

  async function handleToggleBookmark(offerId, btn) {
    if (!state.user) {
      openAuthModal('login');
      showToast('Vui lòng đăng nhập để lưu bài đăng', 'info');
      return;
    }
    const id = Number(offerId);
    const alreadySaved = state.bookmarks.has(id);
    btn.disabled = true;
    try {
      if (alreadySaved) {
        await apiFetch(`/bookmarks/${id}`, { method: 'DELETE' });
        state.bookmarks.delete(id);
        showToast('Đã bỏ lưu bài đăng', 'info');
      } else {
        await apiFetch('/bookmarks', {
          method: 'POST',
          body: JSON.stringify({ offer_id: id }),
        });
        state.bookmarks.add(id);
        showToast('Đã lưu bài đăng vào danh sách yêu thích', 'success');
      }
      saveBookmarksForUser();
      renderFeed();
    } catch (err) {
      showToast(err.message, 'error');
    } finally {
      btn.disabled = false;
    }
  }

  async function handleNeedMatching(offerId, btn) {
    if (!state.user) {
      openAuthModal('login');
      showToast('Đăng nhập trước khi gửi yêu cầu Need Matching', 'info');
      return;
    }
    btn.disabled = true;
    const orig = btn.textContent;
    btn.textContent = 'Đang gửi...';
    try {
      const res = await apiFetch('/requests', {
        method: 'POST',
        body: JSON.stringify({ offer_id: Number(offerId) }),
      });
      showToast(res.message || 'Đã gửi yêu cầu Need Matching thành công!', 'success');
      btn.textContent = '✓ Đã gửi';
    } catch (err) {
      showToast(err.message, 'error');
      btn.disabled = false;
      btn.textContent = orig;
    }
  }

  // ---------- View 2: Dashboard ----------
  async function loadDashboard() {
    if (!state.user) {
      renderDashboard();
      return;
    }
    try {
      const data = await apiFetch('/dashboard');
      state.dashboard.pending_requests = data.pending_requests || [];
      state.dashboard.contracts = data.contracts || [];
      renderAuthHeader();
      renderDashboard();
    } catch (err) {
      showToast(`Không tải được Dashboard: ${err.message}`, 'error');
    }
  }

  function renderDashboard() {
    const u = state.user;
    $('#dashboardGate').classList.toggle('is-hidden', Boolean(u));
    $('#dashboardContent').classList.toggle('is-hidden', !u);
    if (!u) return;

    $('#dashboardStats').innerHTML = `
      <div class="stat-card">
        <div class="stat-label">Số dư Token Skill</div>
        <div class="stat-value">🪙 ${u.token}</div>
        <div class="stat-sub">Dùng 1 Token cho mỗi lớp học tiêu chuẩn</div>
      </div>
      <div class="stat-card">
        <div class="stat-label">Điểm Uy tín (Reputation)</div>
        <div class="stat-value">
          ⭐ ${Number(u.reputation || 0).toFixed(2)}
          ${u.is_elite ? '<span class="elite-chip">ELITE</span>' : ''}
        </div>
        <div class="stat-sub">${u.is_elite ? 'Thuộc Top 25% — được mở lớp 0 Token' : 'Hạng Tiêu chuẩn'}</div>
      </div>
      <div class="stat-card">
        <div class="stat-label">Khế ước đang dạy (Mentor)</div>
        <div class="stat-value">${u.active_contracts} / ${u.max_concurrent}</div>
        <div class="stat-sub">Trạng thái: ${escapeHtml(u.intake_status || 'Chưa mở lớp')}</div>
      </div>
      <div class="stat-card">
        <div class="stat-label">Bài đăng mở lớp</div>
        <div class="stat-value">${u.offer_count} / ${u.max_offers}</div>
        <div class="stat-sub">${u.review_debt ? '⚠️ Đang bị khóa vì Review_Debt' : '✅ Trạng thái tài khoản tốt'}</div>
      </div>
    `;

    // Pending incoming requests
    const reqs = state.dashboard.pending_requests || [];
    $('#pendingReqCountText').textContent = `${reqs.length} yêu cầu`;
    const reqList = $('#pendingRequestsList');

    if (reqs.length === 0) {
      reqList.innerHTML = `
        <div class="empty-state">
          <p class="muted" style="margin:0;">Hiện chưa có học viên nào gửi yêu cầu mới cho lớp của bạn.</p>
        </div>
      `;
    } else {
      reqList.innerHTML = reqs
        .map(
          (r) => `
          <div class="request-card">
            <div>
              <strong>${escapeHtml(r.subject_name)}</strong>
              <div class="muted" style="font-size:0.86rem;">
                Học viên: <strong>${escapeHtml(r.learner_name)}</strong> (${escapeHtml(r.learner_id)})
                • Gửi lúc ${escapeHtml(formatDate(r.created_at))}
              </div>
            </div>
            <div class="request-actions">
              <button type="button" class="btn btn-success btn-sm" data-decision="Agree" data-req-id="${r.request_id}">
                ✓ Chấp nhận (Agree)
              </button>
              <button type="button" class="btn btn-danger-outline btn-sm" data-decision="Decline" data-req-id="${r.request_id}">
                ✕ Từ chối
              </button>
            </div>
          </div>
        `
        )
        .join('');
    }

    // Contracts list
    const filter = state.dashboard.statusFilter;
    const allContracts = state.dashboard.contracts || [];
    const filtered =
      filter === 'ALL' ? allContracts : allContracts.filter((c) => c.status === filter);

    const mandatoryIds = new Set((u.mandatory_reviews || []).map((m) => Number(m.contract_id)));
    const ctList = $('#contractsList');

    if (filtered.length === 0) {
      ctList.innerHTML = `
        <div class="empty-state">
          <p class="muted" style="margin:0;">Không có khế ước nào trong mục này.</p>
        </div>
      `;
    } else {
      ctList.innerHTML = filtered
        .map((c) => {
          const needsMyReview = mandatoryIds.has(Number(c.contract_id));
          return `
            <article class="contract-card">
              <div class="contract-top">
                <div>
                  <h3 class="contract-title">#${c.contract_id} — ${escapeHtml(c.subject_name)}</h3>
                  <span class="muted" style="font-size:0.83rem;">
                    Vai trò của bạn: <strong>${escapeHtml(c.role)}</strong>
                  </span>
                </div>
                <div class="contract-badges">
                  <span class="tag tag-status-${escapeHtml(c.status)}">${escapeHtml(c.status)}</span>
                  <span class="tag tag-category">Review: ${escapeHtml(c.review_status || 'None')}</span>
                </div>
              </div>

              <div class="contract-grid">
                <div>
                  <strong>Đối tác</strong>
                  <span>${escapeHtml(c.partner_name)} (${escapeHtml(c.partner_id)})</span>
                </div>
                <div>
                  <strong>Thông tin liên lạc</strong>
                  <div class="contact-inline">
                    <span>${escapeHtml(c.partner_contact || 'Chưa cập nhật')}</span>
                    ${
                      c.partner_contact
                        ? `<button type="button" class="btn btn-ghost btn-sm" data-copy-contact="${escapeHtml(c.partner_contact)}">Copy</button>`
                        : ''
                    }
                  </div>
                </div>
                <div>
                  <strong>Thời hạn khế ước</strong>
                  <span>${escapeHtml(formatDate(c.start_date))} → ${escapeHtml(formatDate(c.end_date))}</span>
                </div>
              </div>

              <div class="contract-footer">
                <span class="muted" style="font-size:0.82rem;">
                  ${
                    c.review_deadline
                      ? `⏰ Hạn chót đánh giá: <strong>${escapeHtml(formatDate(c.review_deadline))}</strong>`
                      : 'Khế ước chưa bước vào giai đoạn đánh giá'
                  }
                </span>
                ${
                  needsMyReview
                    ? `<button type="button" class="btn btn-primary btn-sm" data-open-review-contract="${c.contract_id}">★ Chấm điểm đối tác</button>`
                    : c.status === 'Awaiting_Review'
                    ? '<span class="tag tag-category">Bạn đã chấm • Đang chờ đối tác</span>'
                    : ''
                }
              </div>
            </article>
          `;
        })
        .join('');
    }
  }

  async function handleRequestDecision(requestId, action, btn) {
    btn.disabled = true;
    try {
      const res = await apiFetch('/contracts/agree', {
        method: 'PUT',
        body: JSON.stringify({ request_id: Number(requestId), action }),
      });
      showToast(res.message || 'Đã xử lý yêu cầu', 'success');
      await Promise.all([refreshMe(false), loadDashboard(), loadFeed()]);
    } catch (err) {
      showToast(err.message, 'error');
      btn.disabled = false;
    }
  }

  // ---------- View 3: Create Offer ----------
  function renderCreateOfferView() {
    const u = state.user;
    $('#createGate').classList.toggle('is-hidden', Boolean(u));
    $('#createContent').classList.toggle('is-hidden', !u);
    if (!u) return;

    $('#quotaElite').textContent = u.is_elite ? 'Elite (Top 25%)' : 'Tiêu chuẩn';
    $('#quotaOffers').textContent = `${u.offer_count} / ${u.max_offers}`;
    $('#quotaContracts').textContent = `${u.active_contracts} / ${u.max_concurrent}`;
    $('#quotaIntake').textContent = u.intake_status || 'Sẽ kích hoạt khi đăng lớp';

    const freeRadio = $('#freeOfferRadio');
    const freeCard = $('#freeOfferOptionCard');
    const freeHint = $('#freeOfferHint');
    if (u.is_elite) {
      freeRadio.disabled = false;
      freeCard.classList.remove('is-disabled');
      freeHint.textContent = 'Bạn là Mentor Elite! Lớp 0 Token đủ chuẩn sẽ nhận x3 điểm uy tín.';
    } else {
      freeRadio.disabled = true;
      if (freeRadio.checked) {
        document.querySelector('input[name="offerPrice"][value="1"]').checked = true;
      }
      freeCard.classList.add('is-disabled');
      freeHint.textContent = 'Chỉ dành cho Mentor Elite (Top 25%) — hiện bạn chưa đủ hạng.';
    }
  }

  async function handleCreateOfferSubmit(e) {
    e.preventDefault();
    const errBox = $('#createOfferError');
    errBox.classList.add('is-hidden');

    const categoryId = Number($('#offerCategory').value);
    const subjectName = $('#offerSubject').value.trim();
    const description = $('#offerDescription').value.trim();
    const price = Number(document.querySelector('input[name="offerPrice"]:checked')?.value ?? 1);
    const durationDays = Number($('#offerDuration').value);

    if (!categoryId || !subjectName) {
      errBox.textContent = 'Vui lòng chọn danh mục và nhập tên môn học.';
      errBox.classList.remove('is-hidden');
      return;
    }
    if (durationDays < 7 || durationDays > 364) {
      errBox.textContent = 'Thời lượng khế ước bắt buộc phải từ 7 đến 364 ngày.';
      errBox.classList.remove('is-hidden');
      return;
    }

    const btn = $('#submitOfferBtn');
    btn.disabled = true;
    btn.textContent = 'Đang đăng lớp...';

    try {
      const res = await apiFetch('/offers', {
        method: 'POST',
        body: JSON.stringify({
          category_id: categoryId,
          subject_name: subjectName,
          description,
          price,
          duration_days: durationDays,
        }),
      });
      showToast(`${res.message || 'Đăng lớp thành công'} (#${res.offer_id})`, 'success');
      $('#createOfferForm').reset();
      $('#offerDuration').value = '14';
      $('#subjectCount').textContent = '0 / 100';
      $('#descCount').textContent = '0 / 200';
      await refreshMe(false);
      switchView('feed');
    } catch (err) {
      errBox.textContent = err.message;
      errBox.classList.remove('is-hidden');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Đăng lớp dạy';
    }
  }

  // ---------- View 4: Notifications ----------
  async function loadNotifications() {
    if (!state.user) {
      renderNotifications();
      return;
    }
    try {
      const data = await apiFetch('/notifications');
      state.notifications = data.notifications || [];
      renderNotifications();
    } catch (err) {
      showToast(`Không tải được thông báo: ${err.message}`, 'error');
    }
  }

  function renderNotifications() {
    const u = state.user;
    $('#notifGate').classList.toggle('is-hidden', Boolean(u));
    const listEl = $('#notifList');
    listEl.classList.toggle('is-hidden', !u);
    if (!u) return;

    const items = state.notifications || [];
    if (items.length === 0) {
      listEl.innerHTML = `
        <div class="empty-state">
          <div class="empty-icon">📭</div>
          <h3>Chưa có thông báo nào</h3>
          <p>Mọi cập nhật về yêu cầu học và khế ước sẽ xuất hiện tại đây.</p>
        </div>
      `;
      return;
    }

    listEl.innerHTML = items
      .map(
        (n) => `
        <article class="notif-card ${n.is_read ? '' : 'is-unread'}">
          <div>
            <span class="notif-type">${escapeHtml(n.type || 'SYSTEM')}</span>
            <p class="notif-msg">${escapeHtml(n.message)}</p>
          </div>
          <span class="notif-time">${escapeHtml(formatDate(n.created_at))}</span>
        </article>
      `
      )
      .join('');
  }

  async function handleMarkAllRead() {
    if (!state.user) return;
    try {
      await apiFetch('/notifications/read', { method: 'PUT' });
      showToast('Đã đánh dấu tất cả thông báo là đã đọc', 'success');
      await Promise.all([refreshMe(false), loadNotifications()]);
    } catch (err) {
      showToast(err.message, 'error');
    }
  }

  // ---------- Auth Modal ----------
  function openAuthModal(tab = 'login') {
    setAuthTab(tab);
    $('#loginError').classList.add('is-hidden');
    $('#registerError').classList.add('is-hidden');
    const modal = $('#authModal');
    if (!modal.open) modal.showModal();
  }

  function setAuthTab(tab) {
    $$('.modal-tab').forEach((btn) => {
      const active = btn.dataset.authTab === tab;
      btn.classList.toggle('is-active', active);
      btn.setAttribute('aria-selected', String(active));
    });
    $('#loginForm').classList.toggle('is-hidden', tab !== 'login');
    $('#registerForm').classList.toggle('is-hidden', tab !== 'register');
  }

  async function performLogin(student_id, password) {
    const data = await apiFetch('/login', {
      method: 'POST',
      body: JSON.stringify({ student_id, password }),
    });
    state.token = data.session_id;
    localStorage.setItem('skillswap_sid', data.session_id);
    $('#authModal').close();
    showToast(`Xin chào ${data.full_name}!`, 'success');
    await refreshMe(true);
    await loadDashboard();
    renderFeed();
  }

  async function handleLoginSubmit(e) {
    e.preventDefault();
    const errBox = $('#loginError');
    errBox.classList.add('is-hidden');
    const sid = $('#loginStudentId').value.trim();
    const pass = $('#loginPassword').value;

    const btn = $('#loginSubmitBtn');
    btn.disabled = true;
    btn.textContent = 'Đang đăng nhập...';
    try {
      await performLogin(sid, pass);
    } catch (err) {
      errBox.textContent = err.message;
      errBox.classList.remove('is-hidden');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Đăng nhập';
    }
  }

  async function handleRegisterSubmit(e) {
    e.preventDefault();
    const errBox = $('#registerError');
    errBox.classList.add('is-hidden');

    const student_id = $('#regStudentId').value.trim();
    const full_name = $('#regFullName').value.trim();
    const contact_info = $('#regContact').value.trim();
    const password = $('#regPassword').value;

    const btn = $('#registerSubmitBtn');
    btn.disabled = true;
    btn.textContent = 'Đang tạo tài khoản...';
    try {
      await apiFetch('/register', {
        method: 'POST',
        body: JSON.stringify({ student_id, full_name, contact_info, password }),
      });
      showToast('Đăng ký thành công (+3 Token)! Đang đăng nhập...', 'success');
      await performLogin(student_id, password);
      $('#registerForm').reset();
    } catch (err) {
      errBox.textContent = err.message;
      errBox.classList.remove('is-hidden');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Tạo tài khoản & nhận 3 Token';
    }
  }

  // ---------- Double-Blind Review Modal ----------
  function updateRatingPreview() {
    const rating = Number(document.querySelector('input[name="rating"]:checked')?.value || 5);
    const myRep = Number(state.user?.reputation || 0);
    const weight = Math.min(Math.log2(myRep + 2), 5.0);
    const delta = (rating - 3.0) * weight;
    const sign = delta > 0 ? '+' : '';
    $('#ratingPreviewText').textContent = `Bạn chọn ${rating} sao • Ước tính tác động uy tín cho đối tác: ${sign}${delta.toFixed(2)} điểm (trọng số ${weight.toFixed(2)})`;
  }

  function openReviewModal(reviewItem) {
    $('#reviewContractId').value = reviewItem.contract_id;
    $('#reviewContext').innerHTML = `
      <div><strong>Khế ước #${escapeHtml(reviewItem.contract_id)}:</strong> ${escapeHtml(reviewItem.subject_name)}</div>
      <div class="muted" style="font-size:0.85rem; margin-top:0.25rem;">
        Đối tác (MSSV): <strong>${escapeHtml(reviewItem.partner_id)}</strong>
        ${reviewItem.review_deadline ? ` • Hạn chót: <strong>${escapeHtml(formatDate(reviewItem.review_deadline))}</strong>` : ''}
      </div>
    `;
    $('#reviewError').classList.add('is-hidden');
    $('#reviewResultBox').classList.add('is-hidden');
    $('#reviewForm').classList.remove('is-hidden');
    $('#star5').checked = true;
    updateRatingPreview();

    const modal = $('#reviewModal');
    if (!modal.open) modal.showModal();
  }

  async function handleReviewSubmit(e) {
    e.preventDefault();
    const errBox = $('#reviewError');
    errBox.classList.add('is-hidden');

    const contract_id = Number($('#reviewContractId').value);
    const rating = Number(document.querySelector('input[name="rating"]:checked')?.value || 5);

    const btn = $('#submitReviewBtn');
    btn.disabled = true;
    btn.textContent = 'Đang gửi...';

    try {
      const res = await apiFetch('/reviews', {
        method: 'POST',
        body: JSON.stringify({ contract_id, rating }),
      });

      const box = $('#reviewResultBox');
      $('#reviewForm').classList.add('is-hidden');
      box.classList.remove('is-hidden');

      if (res.status === 'Completed') {
        box.innerHTML = `
          <h3>🎉 Mở khóa kết quả đánh giá mù kép!</h3>
          <p>Điểm bạn chấm cho đối tác: <strong>${escapeHtml(res.your_rating)} ★</strong></p>
          <p>Điểm đối tác chấm cho bạn: <strong>${escapeHtml(res.partner_rating)} ★</strong></p>
          <p>Điểm uy tín quy đổi (Weighted Score): <strong>${Number(res.weighted_score || 0).toFixed(2)}</strong></p>
          <div class="modal-footer-actions">
            <button type="button" class="btn btn-primary" data-close-modal="reviewModal">Đóng</button>
          </div>
        `;
        showToast('Khế ước đã hoàn tất và công bố điểm đánh giá!', 'success');
      } else {
        box.innerHTML = `
          <h3>✅ Đã ghi nhận đánh giá của bạn</h3>
          <p>${escapeHtml(res.message || 'Đang chờ đối tác chấm điểm để công bố kết quả.')}</p>
          <div class="modal-footer-actions">
            <button type="button" class="btn btn-primary" data-close-modal="reviewModal">Đóng</button>
          </div>
        `;
        showToast('Đã nộp đánh giá thành công!', 'success');
      }

      await Promise.all([refreshMe(false), loadDashboard()]);
    } catch (err) {
      errBox.textContent = err.message;
      errBox.classList.remove('is-hidden');
    } finally {
      btn.disabled = false;
      btn.textContent = 'Gửi đánh giá';
    }
  }

  // ---------- Event Binding ----------
  function bindEvents() {
    $('#brandLink').addEventListener('click', (e) => {
      e.preventDefault();
      switchView('feed');
    });

    $$('.nav-tab').forEach((btn) => {
      btn.addEventListener('click', () => switchView(btn.dataset.view));
    });

    $('#openLoginBtn').addEventListener('click', () => openAuthModal('login'));
    $('#openRegisterBtn').addEventListener('click', () => openAuthModal('register'));
    $('#logoutBtn').addEventListener('click', () => clearSession(true));

    $$('[data-open-auth]').forEach((btn) => {
      btn.addEventListener('click', () => openAuthModal(btn.dataset.openAuth));
    });

    $$('.modal-tab').forEach((btn) => {
      btn.addEventListener('click', () => setAuthTab(btn.dataset.authTab));
    });

    // Delegate modal close & dynamic buttons
    document.addEventListener('click', async (e) => {
      const closeTarget = e.target.closest('[data-close-modal]');
      if (closeTarget) {
        const dialog = document.getElementById(closeTarget.dataset.closeModal);
        if (dialog?.open) dialog.close();
        return;
      }

      const demoBtn = e.target.closest('[data-demo-user]');
      if (demoBtn) {
        $('#loginStudentId').value = demoBtn.dataset.demoUser;
        $('#loginPassword').value = demoBtn.dataset.demoPass;
        return;
      }

      const bmBtn = e.target.closest('[data-bookmark-id]');
      if (bmBtn) {
        handleToggleBookmark(bmBtn.dataset.bookmarkId, bmBtn);
        return;
      }

      const reqBtn = e.target.closest('[data-request-id]');
      if (reqBtn) {
        handleNeedMatching(reqBtn.dataset.requestId, reqBtn);
        return;
      }

      const decBtn = e.target.closest('[data-decision]');
      if (decBtn) {
        handleRequestDecision(decBtn.dataset.reqId, decBtn.dataset.decision, decBtn);
        return;
      }

      const copyBtn = e.target.closest('[data-copy-contact]');
      if (copyBtn) {
        try {
          await navigator.clipboard.writeText(copyBtn.dataset.copyContact);
          showToast('Đã copy thông tin liên lạc!', 'success');
        } catch {
          showToast('Không thể copy tự động, hãy bôi đen để sao chép', 'info');
        }
        return;
      }

      const reviewBtn = e.target.closest('[data-open-review-contract]');
      if (reviewBtn) {
        const cid = Number(reviewBtn.dataset.openReviewContract);
        const item = (state.user?.mandatory_reviews || []).find((m) => Number(m.contract_id) === cid);
        if (item) openReviewModal(item);
      }
    });

    // Close dialogs when clicking backdrop
    ['authModal', 'reviewModal'].forEach((id) => {
      const dialog = document.getElementById(id);
      dialog.addEventListener('click', (e) => {
        if (e.target === dialog) dialog.close();
      });
    });

    // Feed filter & pagination
    $('#feedFilterForm').addEventListener('submit', (e) => {
      e.preventDefault();
      state.feed.page = 1;
      state.feed.q = $('#searchInput').value.trim();
      state.feed.category_id = $('#categoryFilter').value;
      state.feed.free_only = $('#freeOnlyToggle').checked;
      state.feed.bookmarked_only = $('#bookmarkedOnlyToggle').checked;
      loadFeed();
    });

    $('#categoryFilter').addEventListener('change', () => {
      state.feed.page = 1;
      state.feed.category_id = $('#categoryFilter').value;
      loadFeed();
    });

    $('#freeOnlyToggle').addEventListener('change', () => {
      state.feed.page = 1;
      state.feed.free_only = $('#freeOnlyToggle').checked;
      loadFeed();
    });

    $('#bookmarkedOnlyToggle').addEventListener('change', () => {
      state.feed.bookmarked_only = $('#bookmarkedOnlyToggle').checked;
      renderFeed();
    });

    $('#resetFiltersBtn').addEventListener('click', () => {
      $('#searchInput').value = '';
      $('#categoryFilter').value = '';
      $('#freeOnlyToggle').checked = false;
      $('#bookmarkedOnlyToggle').checked = false;
      state.feed = { ...state.feed, page: 1, q: '', category_id: '', free_only: false, bookmarked_only: false };
      loadFeed();
    });

    $('#refreshFeedBtn').addEventListener('click', loadFeed);

    $('#prevPageBtn').addEventListener('click', () => {
      if (state.feed.page > 1) {
        state.feed.page -= 1;
        loadFeed();
      }
    });

    $('#nextPageBtn').addEventListener('click', () => {
      state.feed.page += 1;
      loadFeed();
    });

    // Dashboard controls
    $('#refreshDashboardBtn').addEventListener('click', async () => {
      await Promise.all([refreshMe(false), loadDashboard()]);
    });

    $('#contractStatusFilters').addEventListener('click', (e) => {
      const btn = e.target.closest('[data-status]');
      if (!btn) return;
      state.dashboard.statusFilter = btn.dataset.status;
      $$('#contractStatusFilters .pill-tab').forEach((t) =>
        t.classList.toggle('is-active', t === btn)
      );
      renderDashboard();
    });

    // Create Offer form
    $('#offerSubject').addEventListener('input', (e) => {
      $('#subjectCount').textContent = `${e.target.value.length} / 100`;
    });

    $('#offerDescription').addEventListener('input', (e) => {
      $('#descCount').textContent = `${e.target.value.length} / 200`;
    });

    $$('[data-duration]').forEach((btn) => {
      btn.addEventListener('click', () => {
        $('#offerDuration').value = btn.dataset.duration;
      });
    });

    $('#createOfferForm').addEventListener('submit', handleCreateOfferSubmit);

    // Notifications
    $('#refreshNotifBtn').addEventListener('click', loadNotifications);
    $('#markAllReadBtn').addEventListener('click', handleMarkAllRead);

    // Forms
    $('#loginForm').addEventListener('submit', handleLoginSubmit);
    $('#registerForm').addEventListener('submit', handleRegisterSubmit);
    $('#reviewForm').addEventListener('submit', handleReviewSubmit);
    $$('input[name="rating"]').forEach((r) => r.addEventListener('change', updateRatingPreview));
  }

  // ---------- Init ----------
  async function init() {
    initTheme();
    bindEvents();
    await loadCategories();
    await refreshMe(true);
    if (state.user) {
      loadDashboard();
    }
    await loadFeed();
  }

  init();
})();
